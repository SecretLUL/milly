// Regression tests for the v3.0 Overdrive & Chaos post-commit audit (e42a827).
#include "helpers.h"

#include "core/game.h"
#include "core/net.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

std::shared_ptr<const Values> auditValues(bool fastWaves = true) {
    std::string err;
    auto opt = loadValues((std::filesystem::path(MILLY_SOURCE_DIR) / "config").string(), &err);
    REQUIRE_MESSAGE(opt.has_value(), err);
    auto v = std::make_shared<Values>(std::move(*opt));
    if (fastWaves) {
        v->waves.startEnemies = 1;
        v->waves.enemiesPerWave = 0;
        v->waves.spawnInterval = 0.05f;
        v->waves.rusherFromWave = 1000;
        v->waves.armoredFromWave = 1000;
        v->waves.juggernautFromWave = 1000;
        v->waves.infiltratorFromWave = 1000;
        v->waves.grenadierFromWave = 1000;
        v->waves.sniperFromWave = 1000;
        v->waves.bomberFromWave = 1000;
        v->waves.shieldbearerFromWave = 1000;
        v->waves.pyroFromWave = 1000;
        v->waves.phantomFromWave = 1000;
        v->waves.technicianFromWave = 1000;
        v->specialWaves.fromWave = 1000;
        v->bossWave.startDelay = 0.0f;
        v->commanderVex.health = 40.0f;
        v->commanderVex.shieldMax = 0.0f;
        v->commanderVex.landingDuration = 0.0f;
        v->soldier.health = 40.0f;
    }
    return v;
}

void stepCoopTicks(Game& g, int ticks, const std::array<Input, MAX_COOP_PLAYERS>& inputs = {},
                   const std::array<bool, MAX_COOP_PLAYERS>& active = {}) {
    std::array<std::uint32_t, MAX_COOP_PLAYERS> lag{};
    std::array<std::uint8_t, MAX_COOP_PLAYERS> frac{};
    for (int i = 0; i < ticks; ++i) {
        g.stepCoop(inputs, active, lag, frac);
    }
}

void clearWaveSolo(Game& g) {
    int guard = 0;
    while (g.state().waves.phase == WavePhase::Combat && guard++ < 600) {
        int target = -1;
        for (int i = 0; i < static_cast<int>(g.state().soldiers.size()); ++i) {
            if (g.state().soldiers[static_cast<std::size_t>(i)].alive) {
                target = i;
                break;
            }
        }
        if (target < 0) {
            g.step({0u, 0.0f, 0.0f});
            continue;
        }
        const SoldierState& es = g.state().soldiers[static_cast<std::size_t>(target)];
        const float dist = (es.type == EnemyType::CommanderVex) ? 1.8f : 1.0f;
        g.teleportPlayer(es.figure.pos + Vec3{0.0f, 0.0f, dist}, PI);
        g.step({BTN_KNIFE, PI, 0.0f});
        g.step({0u, PI, 0.0f});
    }
}

void clearWaveCoop(Game& g, const std::array<bool, MAX_COOP_PLAYERS>& active) {
    std::array<Input, MAX_COOP_PLAYERS> idle{};
    int guard = 0;
    while (g.state().waves.phase == WavePhase::Combat && guard++ < 600) {
        int target = -1;
        for (int i = 0; i < static_cast<int>(g.state().soldiers.size()); ++i) {
            if (g.state().soldiers[static_cast<std::size_t>(i)].alive) {
                target = i;
                break;
            }
        }
        if (target < 0) {
            stepCoopTicks(g, 1, idle, active);
            continue;
        }
        const SoldierState& es = g.state().soldiers[static_cast<std::size_t>(target)];
        const float dist = (es.type == EnemyType::CommanderVex) ? 1.8f : 1.0f;
        g.teleportCoopPlayer(0, es.figure.pos + Vec3{0.0f, 0.0f, dist}, PI);
        std::array<Input, MAX_COOP_PLAYERS> stab{};
        stab[0] = {BTN_KNIFE, PI, -0.25f};
        std::array<Input, MAX_COOP_PLAYERS> holdAim{};
        holdAim[0] = {0u, PI, -0.25f};
        stepCoopTicks(g, 1, stab, active);
        for (int w = 0; w < 15 && g.state().waves.phase == WavePhase::Combat &&
                        g.state().soldiers[static_cast<std::size_t>(target)].alive;
             ++w) {
            stepCoopTicks(g, 1, holdAim, active);
        }
    }
}

bool hasEvent(const Game& g, EventKind kind, Event* out = nullptr) {
    for (const Event& e : g.events()) {
        if (e.kind == kind) {
            if (out) *out = e;
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("Audit #1: Kill Tax survives Combat -> Break -> Next Wave transition and expires after next wave") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 8101);
    g.enableCoop(true);
    REQUIRE(g.addCoopPlayer(0, "P1", Loadout{}));
    REQUIRE(g.addCoopPlayer(1, "P2", Loadout{}));
    const std::array<bool, MAX_COOP_PLAYERS> active = {true, true};
    std::array<Input, MAX_COOP_PLAYERS> idle{};

    g.setInvulnerable(true);
    g.setEnemiesStandStill(true);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    stepCoopTicks(g, 1, idle, active);
    REQUIRE(g.state().waves.phase == WavePhase::Combat);

    // Grant Kill Tax to slot 0 during Combat wave 11.
    g.sandboxGrantDuelReward(DuelReward::KillTax, 0);
    CHECK(g.overdrivePlayerForSlot(0).killTaxActive);

    // Clear wave 11 -> transitions to Break; Kill Tax must stay active for wave 12!
    clearWaveCoop(g, active);
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK(g.overdrivePlayerForSlot(0).killTaxActive);

    // Wait through Break into Wave 12 Combat.
    for (int t = 0; t < seconds(25.0f) && g.state().waves.phase == WavePhase::Break; ++t) {
        stepCoopTicks(g, 1, idle, active);
    }
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    REQUIRE(g.state().waves.wave == 12);
    CHECK(g.overdrivePlayerForSlot(0).killTaxActive);

    // Clear wave 12 -> transitions to Break; Kill Tax must now expire.
    clearWaveCoop(g, active);
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK_FALSE(g.overdrivePlayerForSlot(0).killTaxActive);

    // Granting Kill Tax during Break must also stay active for the entire next wave (wave 13).
    g.sandboxGrantDuelReward(DuelReward::KillTax, 0);
    CHECK(g.overdrivePlayerForSlot(0).killTaxActive);
    for (int t = 0; t < seconds(25.0f) && g.state().waves.phase == WavePhase::Break; ++t) {
        stepCoopTicks(g, 1, idle, active);
    }
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    REQUIRE(g.state().waves.wave == 13);
    CHECK(g.overdrivePlayerForSlot(0).killTaxActive);
}

TEST_CASE("Audit #2: Online-Solo (enableCoop(true) + 1 player) enforces all Solo Overdrive rules") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    const std::array<bool, MAX_COOP_PLAYERS> active = {true};
    std::array<Input, MAX_COOP_PLAYERS> idle{};

    // 1. Upgrades never offer Co-op-only cards in Online-Solo.
    for (std::uint64_t seed = 1; seed <= 25; ++seed) {
        Game g(map, values, 8200 + seed);
        g.enableCoop(true);
        REQUIRE(g.addCoopPlayer(0, "SoloOnline", Loadout{}));
        g.startWave(11);
        g.sandboxSetOverdriveActive(true);
        g.sandboxTriggerUpgradeDraft();
        const OverdrivePlayerState op = g.overdrivePlayerForSlot(0);
        REQUIRE(op.promptKind == OverdrivePromptKind::UpgradeCards);
        for (std::uint8_t opt : op.promptOptions) {
            if (opt < RUN_UPGRADE_COUNT) {
                CHECK_FALSE(isCoopOnlyUpgrade(static_cast<RunUpgrade>(opt)));
            }
        }
    }

    // 2. Mystery Crate Tricks never roll AggroMagnet or SelfishDeal in Online-Solo.
    for (std::uint64_t seed = 1; seed <= 30; ++seed) {
        Game g(map, values, 8300 + seed);
        g.enableCoop(true);
        REQUIRE(g.addCoopPlayer(0, "SoloOnline", Loadout{}));
        g.setInvulnerable(true);
        g.startWave(11);
        g.sandboxSetOverdriveActive(true);
        g.sandboxSpawnMysteryCrate(2, MysteryOutcome::None);
        stepCoopTicks(g, 1, idle, active);
        const Vec3 cpos = g.state().overdrive.cratePos;
        g.teleportPlayer(cpos, 0.0f);
        std::array<Input, MAX_COOP_PLAYERS> pressE{};
        pressE[0].buttons = BTN_PLATE;
        stepCoopTicks(g, 2, pressE, active);
        const MysteryOutcome oc = g.state().overdrive.crateOutcome;
        CHECK(oc != MysteryOutcome::AggroMagnet);
        CHECK(oc != MysteryOutcome::SelfishDeal);
    }

    // 3. Duels use Solo Target Challenge mode, filter KillTax, and emit DuelEnd with solo bit 512.
    {
        Game g(map, values, 8401);
        g.enableCoop(true);
        REQUIRE(g.addCoopPlayer(0, "SoloOnline", Loadout{}));
        g.setInvulnerable(true);
        g.startWave(11);
        g.sandboxSetOverdriveActive(true);
        stepCoopTicks(g, 1, idle, active);

        g.sandboxStartDuel(DuelKind::Untouchable, DuelReward::KillTax);
        CHECK(g.state().overdrive.duelActive);
        CHECK(g.state().overdrive.duelReward != DuelReward::KillTax);
        CHECK(g.state().overdrive.duelSoloTarget >= 1);

        bool sawDuelEnd = false;
        int duelEndVal = 0;
        for (int t = 0; t < seconds(values->overdrive.duelDuration) + 5; ++t) {
            stepCoopTicks(g, 1, idle, active);
            Event ev;
            if (hasEvent(g, EventKind::DuelEnd, &ev)) {
                sawDuelEnd = true;
                duelEndVal = ev.value;
                break;
            }
        }
        REQUIRE(sawDuelEnd);
        CHECK((duelEndVal & 512) != 0);
    }
}

TEST_CASE("Audit #3 & #14: Wave-end preserves VEX Mode, prompts queue without overwriting, and Evac vote pauses prompts") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();

    // 1. VEX Mode active at wave-end survives endOverdriveWave()!
    {
        Game g(map, values, 8501);
        g.setInvulnerable(true);
        g.startWave(11);
        g.sandboxSetOverdriveActive(true);
        g.sandboxGrantDuelReward(DuelReward::CommanderVexMode, 0);
        REQUIRE(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon);
        const float remBefore = g.state().player.overdrive.tempWeaponRemaining;
        REQUIRE(remBefore > 10.0f);

        clearWaveSolo(g);
        REQUIRE(g.state().waves.phase == WavePhase::Break);
        CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon);
        CHECK(g.state().player.overdrive.tempWeaponRemaining > 1.0f);
    }

    // 2. Offering UpgradeCards while DictatorMutator is open queues instead of overwriting.
    {
        Game g(map, values, 8502);
        g.setInvulnerable(true);
        g.startWave(13);
        g.sandboxSetOverdriveActive(true);
        g.sandboxGrantDuelReward(DuelReward::DictatorChoice, 0);
        REQUIRE(g.state().player.overdrive.promptKind == OverdrivePromptKind::DictatorMutator);

        g.sandboxTriggerUpgradeDraft();
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::DictatorMutator);

        g.step({BTN_CHOICE_1, 0.0f, 0.0f});
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::UpgradeCards);
    }

    // 3. Evac vote pauses hidden UpgradeCards prompt timer so it never auto-picks invisibly.
    {
        Game g(map, values, 8503);
        g.setInvulnerable(true);
        g.startWave(15);
        g.sandboxSetOverdriveActive(true);
        g.sandboxTriggerUpgradeDraft();
        REQUIRE(g.state().player.overdrive.promptKind == OverdrivePromptKind::UpgradeCards);
        const float remAtStart = g.state().player.overdrive.promptRemaining;

        clearWaveSolo(g);
        REQUIRE(g.state().waves.phase == WavePhase::Break);
        REQUIRE(g.state().overdrive.evacVoteActive);

        for (int t = 0; t < seconds(5.0f); ++t) {
            g.step({0u, 0.0f, 0.0f});
        }
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::UpgradeCards);
        CHECK(g.state().player.overdrive.promptRemaining == doctest::Approx(remAtStart).epsilon(0.15f));
    }
}

TEST_CASE("Audit #4 & #13: Client Weapon Sync (ForbiddenRpg/PeaShooter/WeaponRoulette), PacketOverdriveWorld seed & Mini Corpse") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 8601);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);

    // 1. ForbiddenRpg reconstructed cleanly on client via syncClientWeapon.
    {
        g.mutableState().player.overdrive.tempWeapon = OverdriveTempWeapon::ForbiddenRpg;
        std::array<WeaponState, STATE_WEAPON_SLOTS> slots = g.state().weaponSlots;
        slots[0].weaponClass = static_cast<int>(WeaponClass::Rpg);
        slots[0].magazine = 4;
        slots[0].ammo = 4;
        g.syncClientWeapon(0, slots[0], slots, 2, 255, 0);
        CHECK(g.weapon().weaponClass == WeaponClass::Rpg);
        CHECK(g.weapon().magazine == 4);
        CHECK(g.weapon().fireRate == doctest::Approx(110.0f));
        CHECK_FALSE(g.weapon().automatic);
    }

    // 2. PeaShooter reconstructed cleanly with empty Build{} (no workbench attachments).
    {
        Loadout l;
        l.secondary = WeaponClass::Pistol;
        l.buildOf(WeaponClass::Pistol) = buildFromText("optic=red_dot");
        g.setLoadout(l);
        g.mutableState().player.overdrive.tempWeapon = OverdriveTempWeapon::PeaShooter;
        std::array<WeaponState, STATE_WEAPON_SLOTS> slots = g.state().weaponSlots;
        slots[1].weaponClass = static_cast<int>(WeaponClass::Pistol);
        slots[1].magazine = 1;
        slots[1].ammo = 1;
        g.syncClientWeapon(1, slots[1], slots, 2, 255, 0);
        CHECK(g.weapon().weaponClass == WeaponClass::Pistol);
        CHECK(g.weapon().magazine == 1);
        CHECK(g.buildAtSlot(1) == Build{});
    }

    // 3. WeaponRoulette seed synced via PacketOverdriveWorld and reconstructed identically on client.
    {
        PacketOverdriveWorld ow;
        ow.serverTick = 1234;
        ow.world.active = true;
        ow.world.mutators = {ChaosMutator::WeaponRoulette, ChaosMutator::None};
        ow.player.rouletteSlot = 0;
        ow.player.rouletteSeed = 987654321u;
        const auto raw = packOverdriveWorld(ow);
        CHECK(raw.size() < NET_MTU_BUDGET_BYTES);
        PacketOverdriveWorld out;
        REQUIRE(unpackOverdriveWorld(raw.data(), raw.size(), out));
        CHECK(out.player.rouletteSlot == 0);
        CHECK(out.player.rouletteSeed == 987654321u);

        g.mutableState().player.overdrive = out.player;
        std::array<WeaponState, STATE_WEAPON_SLOTS> slots = g.state().weaponSlots;
        slots[0].weaponClass = static_cast<int>(WeaponClass::Smg);
        g.syncClientWeapon(0, slots[0], slots, 2, 255, 0);
        const Build expected = generateRentalWeaponBuild(*values, WeaponClass::Smg, 987654321u);
        CHECK(g.buildAtSlot(0) == expected);
    }

    // 4. Mini enemy corpse bit 13 encoded in EventKind::EnemyDied and spawnClientCorpse scales ragdoll.
    {
        Game srv(map, values, 8602);
        srv.enableCoop(true);
        REQUIRE(srv.addCoopPlayer(0, "P1", Loadout{}));
        const std::array<bool, MAX_COOP_PLAYERS> active = {true};
        std::array<Input, MAX_COOP_PLAYERS> idle{};
        srv.setInvulnerable(true);
        srv.startWave(11);
        srv.sandboxSetOverdriveActive(true);
        srv.sandboxSetMidWaveEvent(MidWaveEvent::MiniInvasion);
        int miniIdx = -1;
        for (int t = 0; t < seconds(3.0f); ++t) {
            stepCoopTicks(srv, 1, idle, active);
            for (int i = 0; i < static_cast<int>(srv.state().soldiers.size()); ++i) {
                if (srv.state().soldiers[static_cast<std::size_t>(i)].alive &&
                    srv.state().soldiers[static_cast<std::size_t>(i)].mini) {
                    miniIdx = i;
                    break;
                }
            }
            if (miniIdx >= 0) break;
        }
        REQUIRE(miniIdx >= 0);
        srv.setEnemiesStandStill(true);
        srv.mutableState().soldiers[static_cast<std::size_t>(miniIdx)].health = 1.0f;
        const Vec3 mpos = srv.state().soldiers[static_cast<std::size_t>(miniIdx)].figure.pos;
        srv.teleportCoopPlayer(0, mpos + Vec3{0.0f, 0.0f, 1.0f}, PI);
        std::array<Input, MAX_COOP_PLAYERS> stab{};
        stab[0] = {BTN_KNIFE, PI, -0.75f};
        std::array<Input, MAX_COOP_PLAYERS> holdAim{};
        holdAim[0] = {0u, PI, -0.75f};
        bool sawMiniDeath = false;
        for (int t = 0; t < 20 && !sawMiniDeath; ++t) {
            stepCoopTicks(srv, 1, t == 0 ? stab : holdAim, active);
            for (const Event& ev : srv.events()) {
                if (ev.kind == EventKind::EnemyDied && (ev.value & (1 << 13)) != 0) {
                    sawMiniDeath = true;
                    break;
                }
            }
        }
        CHECK(sawMiniDeath);

        const std::size_t corpsesBefore = g.state().corpses.size();
        g.spawnClientCorpse(EnemyType::Juggernaut, false, map.playerSpawn + Vec3{2.0f, 0.0f, 0.0f}, 0.0f, 0.0f, 0,
                            Vec3{0.0f, 5.0f, 0.0f}, true);
        CHECK(g.state().corpses.size() == corpsesBefore + 1);
    }
}

TEST_CASE("Audit #5: Artillery Panic (owner == -2) enemy kills do not grant player kill credit or account XP") {
    auto v = std::make_shared<Values>(*auditValues());
    v->waves.startEnemies = 2;
    const Map map = buildIndustrialMap();

    Game g(map, v, 8701);
    g.setInvulnerable(true);
    g.setEnemiesStandStill(true);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::ArtilleryPanic);
    g.sandboxSetMutator(1, ChaosMutator::None);
    for (int t = 0; t < seconds(2.0f); ++t) g.step({0u, 0.0f, 0.0f});

    int victimIdx = -1;
    for (std::size_t i = 0; i < g.state().soldiers.size(); ++i) {
        if (g.state().soldiers[i].alive) {
            victimIdx = static_cast<int>(i);
            break;
        }
    }
    REQUIRE(victimIdx >= 0);
    g.mutableState().soldiers[static_cast<std::size_t>(victimIdx)].health = 1.0f;
    MortarTarget mt;
    mt.pos = g.state().soldiers[static_cast<std::size_t>(victimIdx)].figure.pos;
    mt.remaining = 0.01f;
    mt.duration = 1.0f;
    mt.radius = 6.0f;
    mt.owner = -2;
    g.mutableState().mortarTargets.push_back(mt);

    g.step({0u, 0.0f, 0.0f});
    CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(victimIdx)].alive);
    CHECK(g.state().hud.kills == 0);
    CHECK(g.state().hud.xpTotal == 0);
    for (const ProgressEvent& pe : g.progressEvents()) {
        CHECK(pe.kind != ProgressEvent::Kind::Kill);
    }
}

TEST_CASE("Audit #6: Rental weapon blocked during temp/roulette weapons, setLoadout & setValues preserve integrity") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 8801);
    g.setInvulnerable(true);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);

    g.sandboxEquipTempWeapon(OverdriveTempWeapon::ForbiddenRpg);
    REQUIRE(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg);
    REQUIRE(g.weapon().magazine == 4);

    LootDrop loan;
    loan.kind = LOOT_RENTAL_WEAPON;
    loan.pos = g.state().player.pos;
    loan.weapon = static_cast<int>(WeaponClass::Smg);
    loan.seed = 4242u;
    loan.age = 0.0f;
    g.mutableState().loot.push_back(loan);
    g.step({0u, 0.0f, 0.0f});
    CHECK_FALSE(g.state().player.hasRentalWeapon);
    CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg);

    g.setValues(values);
    CHECK(g.weapon().magazine == 4);
    CHECK(g.weapon().fireRate == doctest::Approx(110.0f));

    g.setLoadout(Loadout{});
    CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::None);
}

TEST_CASE("Audit #7: Tactical Nuke blocked in Break and thins miniQueue_ in Combat") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 8901);
    g.setInvulnerable(true);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    clearWaveSolo(g);
    REQUIRE(g.state().waves.phase == WavePhase::Break);

    g.sandboxGrantDuelReward(DuelReward::TacticalNuke, 0);
    REQUIRE(g.state().player.overdrive.tacticalNukeArmed);

    // Pressing [F5] in Break must NOT detonate the nuke!
    g.step({BTN_CHOICE_1, 0.0f, 0.0f});
    CHECK(g.state().player.overdrive.tacticalNukeArmed);
    CHECK_FALSE(hasEvent(g, EventKind::TacticalNukeDetonate));

    // Start Combat wave 12 with MiniInvasion -> [F5] detonates and thins miniQueue_ + waves.left.
    g.startWave(12);
    g.sandboxSetMidWaveEvent(MidWaveEvent::MiniInvasion);
    g.step({0u, 0.0f, 0.0f});
    const int leftBefore = g.state().waves.left;
    REQUIRE(leftBefore >= 15);
    g.step({BTN_CHOICE_1, 0.0f, 0.0f});
    CHECK_FALSE(g.state().player.overdrive.tacticalNukeArmed);
    CHECK(hasEvent(g, EventKind::TacticalNukeDetonate));
    CHECK(g.state().waves.left < leftBefore / 2);
}

TEST_CASE("Audit #8 & #20: Stale OverdriveTeammateVisual, removeCoopPlayer & PlayerContextScope slot 0 save") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 9001);
    g.enableCoop(true);
    REQUIRE(g.addCoopPlayer(0, "P1", Loadout{}));
    REQUIRE(g.addCoopPlayer(1, "P2", Loadout{}));
    const std::array<bool, MAX_COOP_PLAYERS> active = {true, true};
    std::array<Input, MAX_COOP_PLAYERS> idle{};

    g.setInvulnerable(true);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    stepCoopTicks(g, 1, idle, active);

    // PlayerContextScope for slot 0 right after stepCoop() (when activePlayer_ == 0) must persist into slots_[0].
    g.sandboxGrantDuelReward(DuelReward::Crown, 0);
    CHECK(g.overdrivePlayerForSlot(0).crownStacks == 1);
    CHECK(g.playerSnapshotData(0).player->overdrive.crownStacks == 1);

    // Open a GodModeStim crate with slot 0 -> expires cleanly from teammateVisuals on the exact expiry tick.
    g.sandboxSpawnMysteryCrate(1, MysteryOutcome::GodModeStim);
    stepCoopTicks(g, 1, idle, active);
    g.teleportPlayer(g.state().overdrive.cratePos, 0.0f);
    std::array<Input, MAX_COOP_PLAYERS> pressE{};
    pressE[0].buttons = BTN_PLATE;
    stepCoopTicks(g, 2, pressE, active);
    stepCoopTicks(g, seconds(values->overdrive.crateRouletteDuration) + 3, idle, active);

    bool hasGodBefore = false;
    for (const auto& tv : g.state().overdrive.teammateVisuals) {
        if (tv.slot == 0 && tv.godMode) hasGodBefore = true;
    }
    REQUIRE(hasGodBefore);

    stepCoopTicks(g, seconds(values->overdrive.godModeDuration) + 3, idle, active);
    bool hasGodAfter = false;
    for (const auto& tv : g.state().overdrive.teammateVisuals) {
        if (tv.slot == 0 && tv.godMode) hasGodAfter = true;
    }
    CHECK_FALSE(hasGodAfter);

    // Removing slot 0 immediately clears it from teammateVisuals.
    g.removeCoopPlayer(0);
    bool slot0Present = false;
    for (const auto& tv : g.state().overdrive.teammateVisuals) {
        if (tv.slot == 0) slot0Present = true;
    }
    CHECK_FALSE(slot0Present);
}

TEST_CASE("Audit #9: Bloodlust + Juggernaut Suit drains at normal rate without 60 Hz damage arrow spam") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 9101);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::Bloodlust);
    g.sandboxSetMutator(1, ChaosMutator::None);
    g.setInvulnerable(true);
    for (int t = 0; t < seconds(2.2f); ++t) g.step({0u, 0.0f, 0.0f});
    g.setInvulnerable(false);

    g.mutableState().player.ksJuggernaut.suitActive = true;
    g.mutableState().player.ksJuggernaut.armorMax = 200.0f;
    g.mutableState().player.ksJuggernaut.armor = 200.0f;
    g.mutableState().player.health = 100.0f;
    g.mutableState().hud.damage.clear();

    for (int t = 0; t < seconds(1.0f); ++t) {
        g.step({0u, 0.0f, 0.0f});
    }
    const float expectedArmor = 200.0f - values->overdrive.bloodlustDrainDps;
    CHECK(g.state().player.ksJuggernaut.armor == doctest::Approx(expectedArmor).epsilon(0.5f));
    CHECK(g.state().player.health == doctest::Approx(100.0f));
    CHECK(g.state().hud.damage.empty());
}

TEST_CASE("Audit #10: One-Shot Fiesta preserves VEX armor, restores full 3-hit HP on start, and does not amplify ToxicFog") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 9201);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);

    g.mutableState().player.health = 30.0f;
    g.sandboxSetMutator(0, ChaosMutator::OneShotFiesta);
    g.sandboxSetMutator(1, ChaosMutator::ToxicFog);
    CHECK(g.state().player.health == doctest::Approx(static_cast<float>(values->overdrive.oneshotPlayerHits) * 50.0f));
    CHECK(g.state().player.armor == doctest::Approx(0.0f));

    g.sandboxGrantDuelReward(DuelReward::CommanderVexMode, 0);
    g.step({0u, 0.0f, 0.0f});
    CHECK(g.state().player.armor >= values->overdrive.vexModeArmor - 1.0f);

    g.setLoadout(Loadout{});
    g.setInvulnerable(true);
    for (int t = 0; t < seconds(values->overdrive.toxicFogGrace + 0.05f); ++t) {
        g.step({0u, 0.0f, 0.0f});
    }
    g.setInvulnerable(false);
    g.mutableState().player.health = 100.0f;
    g.mutableState().player.pos.y = values->overdrive.toxicFogHeight - 1.0f;
    for (int t = 0; t < seconds(0.55f); ++t) {
        g.step({0u, 0.0f, 0.0f});
    }
    CHECK_FALSE(g.state().player.dead);
    CHECK(g.state().player.health > 50.0f);
}

TEST_CASE("Audit #11: Kamikaze Reload internal cooldown blocks reload-cancel frag spam") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 9301);
    g.setInvulnerable(true);
    g.startWave(13);
    g.sandboxSetOverdriveActive(true);
    g.sandboxGrantUpgrade(RunUpgrade::KamikazeReload);

    g.step({BTN_FIRE, 0.0f, 0.0f});
    for (int t = 0; t < 8; ++t) g.step({0u, 0.0f, 0.0f});
    g.step({BTN_RELOAD, 0.0f, 0.0f});
    REQUIRE(g.state().grenades.size() == 1);

    // Cancel reload and immediately reload again (< 2.0 s) -> cooldown blocks 2nd free frag.
    g.mutableState().weapon.reloading = false;
    g.mutableState().weapon.reloadRatio = 0.0f;
    g.step({0u, 0.0f, 0.0f});
    g.step({BTN_RELOAD, 0.0f, 0.0f});
    CHECK(g.state().grenades.size() == 1);
}

TEST_CASE("Audit #20: Conditional Overdrive checksum & wavesPaused_ freezes ToxicFog grace") {
    const auto values = auditValues();
    const Map map = buildIndustrialMap();
    Game g(map, values, 9401);
    g.setInvulnerable(true);
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::ToxicFog);
    g.sandboxSetMutator(1, ChaosMutator::None);

    g.setWavesPaused(true);
    g.mutableState().player.pos.y = values->overdrive.toxicFogHeight - 1.0f;
    g.setInvulnerable(false);
    const float hpBefore = g.state().player.health;
    for (int t = 0; t < seconds(values->overdrive.toxicFogGrace + 2.0f); ++t) {
        g.step({0u, 0.0f, 0.0f});
    }
    CHECK(g.state().player.health == doctest::Approx(hpBefore));

    const std::uint64_t cs1 = g.checksum();
    g.sandboxGrantDuelReward(DuelReward::Crown, 0);
    const std::uint64_t cs2 = g.checksum();
    CHECK(cs1 != cs2);
}
