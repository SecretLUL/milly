// Main simulation tick loop: step due ticks for a frame —
// per-tick input, game core step (solo, co-op, VEX test), event sounds, countdown,
// heartbeat, effects, HUD timers, and progression.
#include "client/main_internal.h"

#include "client/coop_client.h"
#include "client/effects.h"
#include "client/keys.h"
#include "client/options.h"
#include "client/settings.h"
#include "client/text.h"
#include "core/bot.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace milly::main_internal {

namespace {

const char* mysteryOutcomeLabel(MysteryOutcome oc) {
    switch (oc) {
    case MysteryOutcome::None: return "None";
    case MysteryOutcome::ForbiddenMinigun: return "Forbidden Minigun";
    case MysteryOutcome::ForbiddenRpg: return "Forbidden RPG";
    case MysteryOutcome::GodModeStim: return "God Mode Stim";
    case MysteryOutcome::InstantUpgrade: return "Instant Upgrade";
    case MysteryOutcome::HonorDrop: return "Honor Drop";
    case MysteryOutcome::ClownTrap: return "Clown Trap";
    case MysteryOutcome::AggroMagnet: return "Aggro Magnet";
    case MysteryOutcome::SelfishDeal: return "Selfish Deal";
    case MysteryOutcome::PeaShooter: return "Pea Shooter";
    }
    return "Unknown";
}

const char* waveRiskLabel(WaveRisk r) {
    switch (r) {
    case WaveRisk::None: return "None";
    case WaveRisk::MoreSpecialists: return "More Specialists";
    case WaveRisk::Aggressive: return "Aggressive";
    case WaveRisk::NoRegen: return "No Regen";
    }
    return "None";
}

const char* specialWaveLabel(SpecialWave sw) {
    switch (sw) {
    case SpecialWave::None: return "None";
    case SpecialWave::Blackout: return "Blackout";
    case SpecialWave::Ambush: return "Ambush";
    case SpecialWave::JuggernautDeploy: return "Juggernaut Deploy";
    }
    return "None";
}

std::string formatMutatorsText(const std::array<ChaosMutator, 2>& muts) {
    std::string out;
    for (ChaosMutator m : muts) {
        if (m == ChaosMutator::None) continue;
        if (!out.empty()) out += ", ";
        out += chaosMutatorName(m);
    }
    return out.empty() ? std::string("None") : out;
}

void logDeathDamageSummary(AppState& a, const DeathDamageSummary& dr, std::uint64_t worldTick) {
    const std::string fatalSrc = Game::damageSourceLabel(dr.fatalCause, dr.fatalEnemy, dr.fatalMini);
    const std::string mutText = formatMutatorsText(dr.mutators);
    a.log.line("=== %s (Wave %d, Tick %llu, t=%.1f s) ===",
               dr.fatalDownedOnly ? "DOWNED REPORT" : "DEATH REPORT", dr.wave,
               static_cast<unsigned long long>(worldTick),
               static_cast<double>(dr.tick) * TICK_DURATION);
    a.log.line("Fatal blow: %s (%s), raw %.1f dmg | Before hit: HP %.1f/%.0f, Armor %.1f/%.0f",
               fatalSrc.c_str(), downedCauseName(dr.fatalCause), dr.fatalRawDamage, dr.hpBeforeFatal,
               dr.hpMax, dr.armorBeforeFatal, dr.armorMax);
    a.log.line("Context: Overdrive=%s, Hardcore=%s, Mutators=[%s], MidEvent=%s, Duel=%s%s, Risk=%s, Special=%s",
               dr.overdriveActive ? "ON" : "OFF", dr.hardcore ? "ON" : "OFF", mutText.c_str(),
               midWaveEventName(dr.midWaveEvent), dr.duelActive ? duelKindName(dr.duelKind) : "None",
               dr.duelActive ? " (active)" : "", waveRiskLabel(dr.waveRisk), specialWaveLabel(dr.specialWave));

    if (!dr.recentBySource.empty()) {
        a.log.line("Top damage (last 10 s before %s):", dr.fatalDownedOnly ? "down" : "death");
        const std::size_t limit = std::min<std::size_t>(dr.recentBySource.size(), 6u);
        for (std::size_t idx = 0; idx < limit; ++idx) {
            const DamageSourceTotal& st = dr.recentBySource[idx];
            a.log.line("  #%zu%s %s: %.1f dmg (HP %.1f, Armor %.1f, %d %s)", idx + 1u,
                       idx == 0u ? " [MOST DAMAGE]" : "", st.label.c_str(), st.totalDamage, st.healthDamage,
                       st.armorDamage, st.hits, st.hits == 1 ? "hit" : "hits");
        }
    }
    if (!dr.waveBySource.empty()) {
        a.log.line("Top damage (entire Wave %d):", dr.wave);
        const std::size_t limit = std::min<std::size_t>(dr.waveBySource.size(), 8u);
        for (std::size_t idx = 0; idx < limit; ++idx) {
            const DamageSourceTotal& st = dr.waveBySource[idx];
            a.log.line("  #%zu%s %s: %.1f dmg (HP %.1f, Armor %.1f, %d %s)", idx + 1u,
                       idx == 0u ? " [MOST DAMAGE]" : "", st.label.c_str(), st.totalDamage, st.healthDamage,
                       st.armorDamage, st.hits, st.hits == 1 ? "hit" : "hits");
        }
    }
    if (!dr.lastHits.empty()) {
        a.log.line("Last %zu hit(s) before %s:", dr.lastHits.size(), dr.fatalDownedOnly ? "down" : "death");
        for (const DamageLogEntry& h : dr.lastHits) {
            const std::string src = Game::damageSourceLabel(h.cause, h.enemy, h.mini);
            a.log.line("  t=%.2f s (tick %llu): %s (%s) %.1f dmg (HP %.1f->%.1f, Armor %.1f->%.1f)%s",
                       static_cast<double>(h.tick) * TICK_DURATION, static_cast<unsigned long long>(h.tick),
                       src.c_str(), downedCauseName(h.cause), h.armorDamage + h.healthDamage, h.hpBefore, h.hpAfter,
                       h.armorBefore, h.armorAfter, h.lethal ? " [LETHAL]" : "");
        }
    }
}

} // namespace

// Game core: step due ticks for this frame (stops after screenshot tick).
void runTickLoop(AppState& a, FrameContext& f, int due) {
    for (int i = 0; i < due && !a.done; ++i) {
        const std::uint64_t tick = a.world->state().tick;
        Input input;
        if (a.playback) {
            input = a.playback->forTick(static_cast<std::size_t>(tick));
            // If loadout was changed in workbench during recording, apply it at the same tick.
            for (const BuildChange& change : a.playback->buildChanges) {
                if (change.tick == tick) a.world->setLoadout(loadoutFromText(change.build));
            }
        } else {
            const bool tabletOpen = a.live && a.isNapalmTabletOpen();
            const bool controllable = a.live && !a.isOverlayOpen() && !tabletOpen;
            bool useClickAngles = false;
            if (tabletOpen) {
                // Freeze movement, fire, and ADS while picking a target on the Napalm tactical map.
                if (a.napalmCancelPending) {
                    input.buttons = BTN_AIM;
                    a.napalmCancelPending = false;
                    a.napalmOrderPending = false;
                } else if (a.napalmOrderPending) {
                    input.hasNapalmOrder = true;
                    input.napalmX = a.napalmOrderX;
                    input.napalmZ = a.napalmOrderZ;
                    input.napalmDir = a.napalmOrderDir;
                    a.napalmOrderPending = false;
                }
                a.keysRemembered = 0;
                a.clickAnglesRemembered = false;
            } else if (controllable) {
                input.buttons = mergeInputChoice(heldKeys(a.settings, *a.scene == Scene::Probe, a.toggle), a.keysRemembered);
                if (a.clickAnglesRemembered && (a.keysRemembered & BTN_FIRE)) {
                    useClickAngles = true;
                    a.clickAnglesRemembered = false;
                }
                a.keysRemembered = 0;
            } else if (!a.live) {
                input.buttons = mergeInputChoice(a.o.testKeys, gameBitsForCode(a.settings.keys, a.o.testPressedCode));
                if (a.test.testCoopRound && a.o.testKeysAfter != 0 && a.test.testCoopInGameSince >= 0.0 &&
                    f.runtime > a.test.testCoopInGameSince + 0.8) {
                    input.buttons = mergeInputChoice(input.buttons, a.o.testKeysAfter);
                }
            }
            input.yaw = useClickAngles ? a.clickYaw : a.liveYaw;
            input.pitch = useClickAngles ? a.clickPitch : a.livePitch;
            // Route queued Operation Fortress commands (Shop buys, ReadyBreak, LoadoutDrop preset, Pads, Sectors)
            // even while the Shop or Loadout Drop Picker overlay is open (suppressed once WavePhase::End is reached).
            if (!a.fortressCmdQueue.empty()) {
                if (a.isGame && a.world->state().game.waves.phase == WavePhase::End) {
                    a.fortressCmdQueue.clear();
                } else {
                    const QueuedFortressCmd qc = a.fortressCmdQueue.front();
                    a.fortressCmdQueue.pop_front();
                    input.hasFortressCmd = true;
                    input.fortressCmd = static_cast<std::uint8_t>(qc.cmd);
                    input.fortressArg0 = qc.arg0;
                    input.fortressArg1 = qc.arg1;
                }
            }
        }
        if (a.o.record && !f.coopInGame) a.recording.ticks.push_back(input);

        a.prev = a.world->state();
        bool didPvpLookSnap = false;
        if (f.coopInGame) {
            int spectatorTargetSlot = -1;
            if (a.world->state().game.player.bledOut) {
                std::vector<const TeammateState*> alive;
                for (const TeammateState& tm : a.world->state().game.teammates) {
                    if (tm.active && !tm.dead && !tm.bledOut) alive.push_back(&tm);
                }
                if (!alive.empty()) {
                    const int n = static_cast<int>(alive.size());
                    const int idx = ((a.online.spectatorIndex % n) + n) % n;
                    spectatorTargetSlot = alive[static_cast<std::size_t>(idx)]->slot;
                }
            }
            a.coop->setSpectatorSlot(spectatorTargetSlot);
            if (a.isGame && a.world->state().game.pvp.active) {
                const PvpPhase ph = a.world->state().game.pvp.phase;
                if (ph == PvpPhase::Freeze || ph == PvpPhase::RoundEnd || ph == PvpPhase::MatchEnd) {
                    input.buttons &= ~BTN_RELOAD;
                }
            }
            a.coop->stepInGame(*a.world, input);
            float snapY = 0.0f, snapP = 0.0f;
            if (a.coop->consumePvpLookSnap(snapY, snapP)) {
                didPvpLookSnap = true;
                a.liveYaw = snapY;
                a.livePitch = snapP;
                a.clickAnglesRemembered = false;
            }
        } else if (a.test.vexRun.active && a.world->game() && !a.test.vexRun.effect.empty()) {
            const TestVexRun& testVexRun = a.test.vexRun;
            Game& vexGame = *a.world->game();
            vexGame.step(input);
            GameState& vexGs = vexGame.mutableState();
            const std::uint64_t tVex = a.world->state().tick + 1;
            const Vec3 vPos = testVexRun.vexPos;
            const Vec3 pPos = testVexRun.playerPos;
            const Vec3 vFwd = testVexRun.forward;
            const Vec3 vRight = testVexRun.right;
            const std::string& eff = testVexRun.effect;
            std::vector<Event> evList = vexGame.events();
            auto addVexEv = [&](EventKind kind, Vec3 pos, int value = 0, Vec3 dir = {}) {
                Event ev;
                ev.kind = kind;
                ev.pos = pos;
                ev.strength = 1.0f;
                ev.value = value;
                ev.direction = dir;
                ev.player = -1;
                evList.push_back(ev);
            };
            SoldierState* vxEnemy =
                (testVexRun.vexIdx >= 0 && static_cast<std::size_t>(testVexRun.vexIdx) < vexGs.soldiers.size())
                    ? &vexGs.soldiers[static_cast<std::size_t>(testVexRun.vexIdx)]
                    : nullptr;
            const float scale =
                vxEnemy ? std::max(1.0f, vxEnemy->figure.bulk) : enemyBulk(EnemyType::CommanderVex);
            const float shieldBaseMax = std::max(vexGs.vex.shieldMax, vexGame.values().commanderVex.shieldMax);
            vexGs.hud.flashblind = 0.0f;

            if (eff == "landing") {
                vexGs.vex.landingActive = true;
                if (vxEnemy) {
                    const float height = std::max(0.5f, 2.2f - 0.30f * static_cast<float>(tVex));
                    vxEnemy->figure.pos = vPos + Vec3{0.0f, height, 0.0f};
                }
                if (tVex == 1) addVexEv(EventKind::VexAnnounce, vPos);
                if (tVex == 2) addVexEv(EventKind::VexLanding, vPos);
            } else if (eff == "laser") {
                vexGs.vex.warnLaserActive = true;
                vexGs.vex.warnLaserFrom = vPos + Vec3{0.0f, 1.50f * scale, 0.0f};
                vexGs.vex.warnLaserTo = pPos + Vec3{0.0f, 1.32f, 0.0f} + vRight * 0.55f;
                if (tVex == 2) {
                    addVexEv(EventKind::VexLaserWarn, vexGs.vex.warnLaserFrom, 0,
                             normalized(vexGs.vex.warnLaserTo - vexGs.vex.warnLaserFrom));
                }
            } else if (eff == "mortar") {
                if (vexGs.mortarTargets.size() < 3) {
                    vexGs.mortarTargets.clear();
                    const Vec3 targets[3] = {
                        pPos + vFwd * 7.8f,
                        pPos + vFwd * 10.6f - vRight * 4.0f,
                        pPos + vFwd * 10.6f + vRight * 4.0f,
                    };
                    for (int k = 0; k < 3; ++k) {
                        MortarTarget mt;
                        mt.pos = {targets[k].x, 0.0f, targets[k].z};
                        mt.remaining = 1.4f + 0.15f * static_cast<float>(k);
                        mt.duration = 1.8f;
                        mt.radius = 3.2f;
                        mt.owner = -1;
                        vexGs.mortarTargets.push_back(mt);
                    }
                }
                if (tVex == 2) addVexEv(EventKind::MortarIncoming, pPos + vFwd * 7.8f);
            } else if (eff == "rockets") {
                vexGs.vex.moduleMask |= 0x01u;
                vexGs.vex.rocketLaserActive = true;
                vexGs.vex.rocketTargets[0] = pPos + vFwd * 7.5f + Vec3{0.0f, 0.25f, 0.0f};
                vexGs.vex.rocketTargets[1] = pPos + vFwd * 8.6f - vRight * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                vexGs.vex.rocketTargets[2] = pPos + vFwd * 8.6f + vRight * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                const Vec3 rocketStart = vPos + Vec3{0.0f, 1.98f * scale, 0.0f};
                if (tVex == 2) addVexEv(EventKind::VexRocketSalvo, rocketStart);
                if (tVex == 5) {
                    for (int r = 0; r < 3; ++r) {
                        const Vec3 dir = normalized(vexGs.vex.rocketTargets[static_cast<std::size_t>(r)] - rocketStart);
                        Grenade gr;
                        gr.kind = GRENADE_ROCKET;
                        gr.pos = rocketStart + dir * (1.2f + 0.45f * static_cast<float>(r));
                        gr.vel = dir * 24.0f;
                        gr.fromEnemy = true;
                        gr.owner = -1;
                        gr.damage = 40.0f;
                        gr.radius = 4.5f;
                        gr.gravity = 0.01f;
                        vexGs.grenades.push_back(gr);
                    }
                }
            } else if (eff == "blackout") {
                vexGs.waves.bossBlackoutRemaining = 14.5f;
                if (tVex == 2) addVexEv(EventKind::VexBlackoutHack, vPos);
            } else if (eff == "shield") {
                vexGs.vex.moduleMask |= 0x06u;
                vexGs.vex.shieldActive = true;
                vexGs.vex.shieldMax = shieldBaseMax;
                vexGs.vex.shield = shieldBaseMax;
                if (tVex == 2) addVexEv(EventKind::VexShieldOverload, vPos);
            } else if (eff == "napalm") {
                vexGs.vex.napalmActive = true;
                vexGs.vex.napalmStart = vPos - vFwd * 2.2f;
                vexGs.vex.napalmEnd = pPos + vFwd * 4.0f;
                vexGs.vex.napalmRem = 5.5f;
            } else if (eff == "jump") {
                vexGs.vex.jumpActive = true;
                if (vxEnemy) vxEnemy->figure.pos = vPos + Vec3{0.0f, 1.6f, 0.0f};
                if (tVex == 2) addVexEv(EventKind::VexExoJump, vPos);
            } else if (eff == "bodyguards") {
                vexGs.vex.flareActive = true;
                vexGs.vex.flarePos = vPos - vRight * (1.7f * scale);
                if (tVex == 2) {
                    addVexEv(EventKind::VexFlare, vexGs.vex.flarePos);
                    addVexEv(EventKind::VexBodyguardCall, vPos + vRight * 4.2f,
                             static_cast<int>(EnemyType::Pyro));
                }
            } else if (eff == "buff") {
                vexGs.player.vexBuffKind = VexBuffKind::Damage;
                vexGs.player.vexBuffWaves = 2;
                if (tVex == 2) addVexEv(EventKind::VexDefeated, vPos, static_cast<int>(VexBuffKind::Damage));
            } else if (eff == "all") {
                vexGs.vex.moduleMask = 0x07u;
                vexGs.vex.overheated = true;
                vexGs.vex.shieldActive = true;
                vexGs.vex.shieldMax = shieldBaseMax;
                vexGs.vex.shield = shieldBaseMax * 0.85f;
                vexGs.vex.warnLaserActive = true;
                vexGs.vex.warnLaserFrom = vPos + Vec3{0.0f, 1.50f * scale, 0.0f};
                vexGs.vex.warnLaserTo = pPos + Vec3{0.0f, 1.32f, 0.0f} + vRight * 0.55f;
                vexGs.vex.rocketLaserActive = true;
                vexGs.vex.rocketTargets[0] = pPos + vFwd * 7.8f + Vec3{0.0f, 0.25f, 0.0f};
                vexGs.vex.rocketTargets[1] = pPos + vFwd * 8.8f - vRight * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                vexGs.vex.rocketTargets[2] = pPos + vFwd * 8.8f + vRight * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                vexGs.vex.flareActive = true;
                vexGs.vex.flarePos = vPos - vRight * (1.7f * scale);
                vexGs.vex.napalmActive = true;
                vexGs.vex.napalmStart = vPos - vFwd * 2.2f;
                vexGs.vex.napalmEnd = pPos + vFwd * 4.0f;
                vexGs.vex.napalmRem = 5.5f;
                vexGs.player.vexBuffKind = VexBuffKind::Damage;
                vexGs.player.vexBuffWaves = 2;
                if (vexGs.mortarTargets.empty()) {
                    MortarTarget mt;
                    mt.pos = {pPos.x + vFwd.x * 9.5f - vRight.x * 4.2f, 0.0f,
                              pPos.z + vFwd.z * 9.5f - vRight.z * 4.2f};
                    mt.remaining = 1.4f;
                    mt.duration = 1.8f;
                    mt.radius = 3.2f;
                    mt.owner = -1;
                    vexGs.mortarTargets.push_back(mt);
                }
                switch (tVex) {
                case 1: addVexEv(EventKind::VexAnnounce, vPos); break;
                case 2: addVexEv(EventKind::VexLanding, vPos); break;
                case 3: addVexEv(EventKind::VexPhaseChange, vPos, 2); break;
                case 4: addVexEv(EventKind::VexPhaseChange, vPos, 3); break;
                case 5:
                    addVexEv(EventKind::VexLaserWarn, vexGs.vex.warnLaserFrom, 0,
                             normalized(vexGs.vex.warnLaserTo - vexGs.vex.warnLaserFrom));
                    break;
                case 6:
                    addVexEv(EventKind::VexFlare, vexGs.vex.flarePos);
                    addVexEv(EventKind::VexBodyguardCall, vPos + vRight * 4.2f,
                             static_cast<int>(EnemyType::Pyro));
                    break;
                case 7: addVexEv(EventKind::VexRocketSalvo, vPos + Vec3{0.0f, 1.98f * scale, 0.0f}); break;
                case 8:
                    vexGs.waves.bossBlackoutRemaining = 14.5f;
                    addVexEv(EventKind::VexBlackoutHack, vPos);
                    break;
                case 9: addVexEv(EventKind::VexShieldOverload, vPos); break;
                case 10: addVexEv(EventKind::VexShieldBreak, vPos); break;
                case 11: addVexEv(EventKind::VexModuleDestroyed, vPos, PART_VEX_ARMOR); break;
                case 12: addVexEv(EventKind::VexExoJump, vPos); break;
                case 13: addVexEv(EventKind::VexDefeated, vPos, static_cast<int>(VexBuffKind::Damage)); break;
                default: break;
                }
            }
            a.world->finishCoopClientStep(std::move(evList));
        } else {
            a.world->step(input);
        }
        if (a.world->game()) {
            float carryYaw = 0.0f, carryPitch = 0.0f;
            a.world->game()->consumeRecoilCarry(carryYaw, carryPitch);
            const PlayerState& psCarry = a.world->state().game.player;
            if (!a.playback && a.live && !a.isOverlayOpen() && !didPvpLookSnap && !psCarry.dead && !psCarry.bledOut &&
                (carryYaw != 0.0f || carryPitch != 0.0f)) {
                a.liveYaw += carryYaw;
                const float oldPitch = a.livePitch;
                a.livePitch = std::clamp(a.livePitch + carryPitch, -MAX_PITCH, MAX_PITCH);
                const float appliedPitch = a.livePitch - oldPitch;
                if (a.clickAnglesRemembered) {
                    a.clickYaw += carryYaw;
                    a.clickPitch = std::clamp(a.clickPitch + appliedPitch, -MAX_PITCH, MAX_PITCH);
                }
                a.prev.game.player.recoilYaw -= carryYaw;
                a.prev.game.player.recoilPitch -= appliedPitch;
            }
        }
        const GameState& gsNow = a.world->state().game;
        const bool hasSpectatorAudio = a.isGame && gsNow.player.bledOut && gsNow.spectator.active;
        const Vec3 listenerTick =
            a.isGame ? (hasSpectatorAudio
                            ? (gsNow.spectator.player.pos + Vec3{0.0f, gsNow.spectator.player.eyeHeight, 0.0f})
                            : (gsNow.player.pos + Vec3{0.0f, gsNow.player.eyeHeight, 0.0f}))
                     : a.world->state().player.pos;
        bool allPlatesBroken = false;
        if (a.isGame) {
            const PlayerState& psPrev = a.prev.game.player;
            const PlayerState& psNow = a.world->state().game.player;
            // All plates broken: armor drops from > 0 to <= 0 during active play
            // (works identically in solo, sandbox, and co-op without protocol changes;
            // no false trigger on spawn, menu, death with 0 armor, or co-op spectator entry).
            allPlatesBroken = psPrev.armorMax > 0.01f && psNow.armorMax > 0.01f &&
                              std::fabs(psNow.armorMax - psPrev.armorMax) < 0.01f &&
                              !psPrev.dead && !psPrev.downed && !psPrev.bledOut &&
                              !psNow.bledOut &&
                              psPrev.armor > 0.01f && psNow.armor <= 0.01f;
        }
        const int audioSlot =
            f.coopInGame ? ((hasSpectatorAudio && a.online.spectatorFirstPerson) ? gsNow.spectator.slot : a.coop->ownSlot()) : -1;
        if (a.audioOn) playEvents(*a.audio, *a.world, listenerTick, a.jitter, a.audioTick, audioSlot, allPlatesBroken);
        // Tactical wave countdown sound for the last 5 seconds (5, 4 calm; 3, 2, 1 sharper & rising).
        // Works identically in solo, sandbox, and co-op; silent on pause, menu, sandbox stop, and wave skip.
        if (a.isGame) {
            const WaveState& wsPrev = a.prev.game.waves;
            const WaveState& wsNow = a.world->state().game.waves;
            const bool inCountdownPhase =
                wsNow.phase == WavePhase::Prep || wsNow.phase == WavePhase::Break;
            if (!inCountdownPhase || wsNow.remaining <= 0.0f || wsNow.remaining > 5.0f ||
                wsNow.wave != a.audioTick.lastCountdownWave) {
                a.audioTick.lastCountdownSec = 0;
                a.audioTick.lastCountdownWave = wsNow.wave;
            }
            if (inCountdownPhase && !wsNow.paused && !a.world->state().game.player.dead &&
                wsNow.remaining > 0.0f && wsNow.remaining <= 5.0f) {
                const float diff = wsPrev.remaining - wsNow.remaining;
                const bool countingDown = wsPrev.phase == wsNow.phase && wsPrev.wave == wsNow.wave &&
                                          !wsPrev.paused && diff > 1.0e-5f && diff < 0.75f;
                const int secNow = static_cast<int>(std::ceil(wsNow.remaining));
                if (countingDown && secNow >= 1 && secNow <= 5 &&
                    (a.audioTick.lastCountdownSec == 0 || secNow < a.audioTick.lastCountdownSec)) {
                    a.audioTick.lastCountdownSec = secNow;
                    if (a.audioOn) {
                        if (secNow <= 3) {
                            const float pitch = secNow == 3 ? 1.00f : (secNow == 2 ? 1.0595f : 1.1225f);
                            const float vol = secNow == 3 ? 0.86f : (secNow == 2 ? 0.93f : 1.00f);
                            a.audio->play(SoundId::WaveCountdownUrgent, nullptr, vol, pitch);
                        } else {
                            const float pitch = secNow == 5 ? 1.00f : 1.03f;
                            const float vol = secNow == 5 ? 0.74f : 0.82f;
                            a.audio->play(SoundId::WaveCountdown, nullptr, vol, pitch);
                        }
                    }
                }
            }
            // Tactical 1v1 PvP round-start countdown sound (matches PvE wave countdown: 3, 2, 1 rising + GO via WaveStart).
            const PvpState& pvpNow = a.world->state().game.pvp;
            const bool inPvpCountdown = pvpNow.active && pvpNow.phase == PvpPhase::Freeze;
            if (!inPvpCountdown || pvpNow.timer <= 0.0f || pvpNow.timer > 5.0f ||
                static_cast<int>(pvpNow.round) != a.audioTick.lastPvpCountdownRound) {
                a.audioTick.lastPvpCountdownSec = 0;
                a.audioTick.lastPvpCountdownRound = inPvpCountdown ? static_cast<int>(pvpNow.round) : -1;
            }
            if (inPvpCountdown && pvpNow.timer > 0.0f && pvpNow.timer <= 5.0f) {
                const int secNow = static_cast<int>(std::ceil(pvpNow.timer - 1.0e-4f));
                if (secNow >= 1 && secNow <= 5 &&
                    (a.audioTick.lastPvpCountdownSec == 0 || secNow < a.audioTick.lastPvpCountdownSec)) {
                    a.audioTick.lastPvpCountdownSec = secNow;
                    if (a.audioOn) {
                        if (secNow <= 3) {
                            const float pitch = secNow == 3 ? 1.00f : (secNow == 2 ? 1.0595f : 1.1225f);
                            const float vol = secNow == 3 ? 0.86f : (secNow == 2 ? 0.93f : 1.00f);
                            a.audio->play(SoundId::WaveCountdownUrgent, nullptr, vol, pitch);
                        } else {
                            const float pitch = secNow == 5 ? 1.00f : 1.03f;
                            const float vol = secNow == 5 ? 0.74f : 0.82f;
                            a.audio->play(SoundId::WaveCountdown, nullptr, vol, pitch);
                        }
                    }
                }
            }
        }
        // Low-health heartbeat & EMP crackle (silenced once round ends or Results screen is open).
        if (a.isGame && a.world->game()) {
            PlayerState healthyDummy;
            healthyDummy.health = 100.0f;
            healthyDummy.healthMax = 100.0f;
            const GameState& gsHeart = a.world->state().game;
            const bool audioFrozenForEnd = gsHeart.waves.phase == WavePhase::End || a.ui.resultsOpen;
            const PlayerState& heartPs =
                audioFrozenForEnd
                    ? healthyDummy
                    : (gsHeart.player.bledOut ? (gsHeart.spectator.active ? gsHeart.spectator.player : healthyDummy)
                                              : gsHeart.player);
            const LowHealthAudio lha = lowHealthAudio(heartPs);
            if (lha.beatsPerMin > 0.0f) {
                a.heartbeatRem -= static_cast<float>(TICK_DURATION);
                if (a.heartbeatRem <= 0.0f) {
                    if (a.audioOn) {
                        a.audio->play(SoundId::Heartbeat, nullptr, 0.55f + 0.45f * lha.muffle);
                        ++a.heartbeats;
                    }
                    a.heartbeatRem += 60.0f / lha.beatsPerMin;
                }
            } else {
                a.heartbeatRem = 0.0f; // beats immediately next time
            }
            if (a.isGame && !audioFrozenForEnd && !a.wb.open && !gsHeart.player.dead && !gsHeart.player.bledOut &&
                gsHeart.player.empRemaining > 0.12f) {
                a.empCrackleRem -= static_cast<float>(TICK_DURATION);
                if (a.empCrackleRem <= 0.0f) {
                    if (a.audioOn) a.audio->play(SoundId::EmpCrackle, nullptr, 0.42f, a.jitter.pitch(0.08f));
                    a.empCrackleRem = 0.52f;
                }
            } else {
                a.empCrackleRem = 0.0f;
            }
        }
        // Effects are generated after every tick from its events, even without audio or rendering:
        // this guarantees a frame at the same tick always looks identical (real-time or fast-forward).
        a.effects->process(*a.world, a.settings, a.aspectRatio, f.coopInGame ? a.coop->ownSlot() : -1);
        if (a.isGame) {
            const double tickTime = static_cast<double>(a.world->state().tick) * TICK_DURATION;
            if (tickTime < a.audioTick.vexSubtitleLastTick) {
                a.audioTick.vexVoiceCooldown = VexVoiceTickCooldown{};
                a.audioTick.vexSubtitleLine = 0;
                a.audioTick.vexSubtitleStart = -100.0;
                a.audioTick.vexSubtitleDuration = 0.0f;
            }
            a.audioTick.vexSubtitleLastTick = tickTime;
            const int ownHudSlot = f.coopInGame ? a.coop->ownSlot() : 0;
            // Client-side tick-deterministic multi-kill streak chain tracking (Chain XP, Clutch Save, New Record).
            {
                auto resetStreakChain = [&](bool promoteRecord) {
                    if (promoteRecord && a.banner.streakNewRecordKills > a.banner.streakPreMatchBest) {
                        a.banner.streakPreMatchBest = a.banner.streakNewRecordKills;
                    }
                    a.banner.streakChainXp = 0;
                    a.banner.streakLastKills = 0;
                    a.banner.streakLastAge = 0.0f;
                    a.banner.streakClutchSaveTime = -100.0;
                    a.banner.streakNewRecordTime = -100.0;
                    a.banner.streakNewRecordKills = 0;
                    a.banner.streakRecordChimePending = false;
                };
                const bool tickReset = tickTime < a.banner.streakLastTickTime || a.world->state().tick <= 1;
                const bool roundReset =
                    (gsNow.waves.phase == WavePhase::Prep && a.prev.game.waves.phase != WavePhase::Prep);
                bool hadRestart = false;
                for (const Event& ev : a.world->events()) {
                    if (ev.kind == EventKind::Restart && (!f.coopInGame || ev.player < 0 || ev.player == ownHudSlot)) {
                        hadRestart = true;
                        a.ui.shopState.quickPadId = -1;
                        break;
                    }
                }
                if (!a.banner.streakPreMatchBestInit || tickReset || roundReset) {
                    resetStreakChain(false);
                    a.banner.streakPreMatchBest = a.progress.stats.bestStreak;
                    a.banner.streakPreMatchBestInit = true;
                } else if (hadRestart) {
                    resetStreakChain(true);
                }
                a.banner.streakLastTickTime = tickTime;

                const int curKills = gsNow.hud.streak;
                if (curKills <= 1) {
                    resetStreakChain(true);
                } else {
                    const AwardPopup* latestStreak = nullptr;
                    for (const AwardPopup& aw : gsNow.hud.awards) {
                        if (aw.streak) latestStreak = &aw;
                    }
                    if (a.banner.streakLastKills > 0 &&
                        (curKills < a.banner.streakLastKills ||
                         (latestStreak && latestStreak->age + 0.10f < a.banner.streakLastAge &&
                          curKills <= a.banner.streakLastKills))) {
                        resetStreakChain(true);
                    }
                    const int prevKills = a.banner.streakLastKills;
                    const float prevAge = a.banner.streakLastAge;
                    if (curKills > prevKills) {
                        const float window =
                            (a.values && a.values->streaks.window > 0.0f) ? a.values->streaks.window : 2.5f;
                        const float clutchMargin = std::min(0.65f, 0.35f * window);
                        if (prevKills >= 2 && curKills >= 3 && prevAge >= window - clutchMargin && prevAge <= window) {
                            a.banner.streakClutchSaveTime = tickTime;
                        }
                        const int startK = std::max(2, prevKills + 1);
                        for (int k = startK; k <= curKills; ++k) {
                            int stepXp = a.values ? a.values->streaks.xpFor(k) : 0;
                            for (auto it = gsNow.hud.awards.rbegin(); it != gsNow.hud.awards.rend(); ++it) {
                                if (it->streak && it->kills == k && it->age <= 0.10f) {
                                    stepXp = it->xp;
                                    break;
                                }
                            }
                            a.banner.streakChainXp += stepXp;
                        }
                        if (curKills > a.banner.streakPreMatchBest && curKills >= 3) {
                            if (a.banner.streakNewRecordKills == 0) {
                                a.banner.streakNewRecordTime = tickTime;
                                a.banner.streakRecordChimePending = true;
                            }
                            a.banner.streakNewRecordKills = curKills;
                        }
                    }
                    a.banner.streakLastKills = curKills;
                    if (latestStreak) {
                        a.banner.streakLastAge = latestStreak->age;
                    } else if (curKills > prevKills) {
                        a.banner.streakLastAge = 0.0f;
                    } else {
                        a.banner.streakLastAge += static_cast<float>(TICK_DURATION);
                    }
                }
            }
            for (const Event& ev : a.world->events()) {
                VexVoiceHit vexVoice;
                if (checkVexVoice(ev, *a.world, a.audioTick.vexVoiceCooldown, vexVoice)) {
                    a.audioTick.vexSubtitleLine = vexVoice.line;
                    a.audioTick.vexSubtitleStart = tickTime + static_cast<double>(vexVoice.delay);
                    a.audioTick.vexSubtitleDuration = vexVoice.duration;
                    if (a.audioOn) a.audio->play(vexVoice.sound, nullptr, 1.0f, 1.0f, vexVoice.delay);
                }
                if (ev.kind == EventKind::PyroTankExplosion) {
                    a.banner.lastTankExplosionTime = tickTime;
                } else if (ev.kind == EventKind::DroneExplosion) {
                    a.banner.lastDroneExplosionTime = tickTime;
                    a.banner.lastDroneSelf = (ev.value == ownHudSlot || ev.value < 0);
                } else if (ev.kind == EventKind::VexAnnounce) {
                    a.banner.lastVexAnnounceTime = tickTime;
                } else if (ev.kind == EventKind::VexPhaseChange) {
                    a.banner.lastVexPhaseChangeTime = tickTime;
                    a.banner.lastVexPhaseChangeNum = ev.value;
                } else if (ev.kind == EventKind::VexShieldBreak) {
                    a.banner.lastVexShieldBreakTime = tickTime;
                } else if (ev.kind == EventKind::VexModuleDestroyed) {
                    a.banner.lastVexModuleDestroyedTime = tickTime;
                    a.banner.lastVexModuleDestroyedPart = ev.value;
                } else if (ev.kind == EventKind::VexBodyguardCall) {
                    a.banner.lastVexBodyguardTime = tickTime;
                    a.banner.lastVexBodyguardType = ev.value;
                } else if (ev.kind == EventKind::VexDefeated) {
                    a.banner.lastVexDefeatedTime = tickTime;
                    a.banner.lastVexDefeatedBuff = ev.value;
                } else if (ev.kind == EventKind::OverdriveEngaged) {
                    a.banner.lastOverdriveEngagedTime = tickTime;
                    a.banner.lastOverdriveEngagedKind = ev.value;
                } else if (ev.kind == EventKind::EvacStart) {
                    a.banner.lastEvacStartTime = tickTime;
                } else if (ev.kind == EventKind::ChaosMutatorAnnounce) {
                    a.banner.lastMutatorAnnounceTime = tickTime;
                    a.banner.lastMutatorAnnounceCode = ev.value;
                } else if (ev.kind == EventKind::MidWaveEventStart) {
                    a.banner.lastMidWaveStartTime = tickTime;
                    a.banner.lastMidWaveStartKind = ev.value;
                } else if (ev.kind == EventKind::WeaponRouletteSwap && ev.player == ownHudSlot) {
                    a.banner.lastRouletteSwapTime = tickTime;
                    a.banner.lastRouletteSwapWeapon = static_cast<int>(ev.weapon);
                } else if ((ev.kind == EventKind::UpgradePicked || ev.kind == EventKind::UpgradeLost) &&
                           ev.player == ownHudSlot) {
                    a.banner.lastUpgradeToastTime = tickTime;
                    a.banner.lastUpgradeToastCode = ev.value;
                    a.banner.lastUpgradeToastLost = (ev.kind == EventKind::UpgradeLost);
                } else if (ev.kind == EventKind::MysteryCrateSpawn) {
                    a.banner.lastMysterySpawnTime = tickTime;
                } else if (ev.kind == EventKind::MysteryCrateResult) {
                    a.banner.lastMysteryOutcomeTime = tickTime;
                    a.banner.lastMysteryOutcomeKind = ev.value;
                    a.banner.lastMysteryOutcomePlayer = ev.player;
                } else if (ev.kind == EventKind::DuelStart) {
                    a.banner.lastDuelStartTime = tickTime;
                    a.banner.lastDuelStartKind = ev.value & 0xFF;
                    a.banner.lastDuelStartReward = (ev.value >> 8) & 0xFF;
                } else if (ev.kind == EventKind::DuelEnd) {
                    a.banner.lastDuelEndTime = tickTime;
                    a.banner.lastDuelEndReward = ev.value & 0xFF;
                    a.banner.lastDuelEndWon = (ev.value & 256) != 0;
                    a.banner.lastDuelEndSolo = (ev.value & 512) != 0;
                    std::string winnerName;
                    if (ev.player >= 0) {
                        if (ev.player == ownHudSlot) {
                            winnerName = !a.settings.playerName.empty() ? a.settings.playerName
                                                                        : std::string(T("killfeed.you", "You"));
                        } else if (f.coopInGame && ev.player < MAX_COOP_PLAYERS) {
                            winnerName = a.coop->lobby().players[static_cast<std::size_t>(ev.player)].name;
                            if (winnerName.empty()) {
                                for (const TeammateState& tm : a.world->state().game.teammates) {
                                    if (tm.slot == ev.player && !tm.name.empty()) {
                                        winnerName = tm.name;
                                        break;
                                    }
                                }
                            }
                        }
                        if (winnerName.empty()) winnerName = Tw("Player ") + std::to_string(ev.player + 1);
                    }
                    a.banner.lastDuelEndWinner = winnerName;
                } else if (ev.kind == EventKind::DictatorChosen) {
                    a.banner.lastDictatorChosenTime = tickTime;
                    a.banner.lastDictatorChosenMutator = ev.value;
                } else if (ev.kind == EventKind::TacticalNukeDetonate) {
                    a.banner.lastNukeDetonateTime = tickTime;
                    a.banner.lastNukeDetonateKills = ev.value;
                } else if (ev.kind == EventKind::FortressCash &&
                           (!f.coopInGame || ev.player < 0 || ev.player == ownHudSlot) && ev.value != 0) {
                    std::erase_if(a.banner.cashPopups, [&](const auto& cp) {
                        return tickTime < cp.time || (tickTime - cp.time) > 1.75;
                    });
                    if (a.banner.cashPopups.size() >= 8) a.banner.cashPopups.erase(a.banner.cashPopups.begin());
                    a.banner.cashPopups.push_back({ev.value, tickTime});
                } else if (ev.kind == EventKind::FortressOnline) {
                    a.banner.lastFortressOnlineTime = tickTime;
                } else if (ev.kind == EventKind::FortressSector && (ev.value & 0xF0) == FORTRESS_SEC_EV_UNLOCKED) {
                    a.banner.lastFortressSectorUnlockTime = tickTime;
                    a.banner.lastFortressSectorUnlockId = ev.value & 0x0F;
                }

                // Detailed wave / Overdrive / Boss / Death timeline logging into protokoll.txt.
                const std::uint64_t wTick = a.world->state().tick;
                const GameState& logGs = a.world->state().game;
                if (ev.kind == EventKind::WaveStart) {
                    const int wNum = std::max(static_cast<int>(std::lround(ev.strength)), logGs.waves.wave);
                    a.log.line("Wave %d start (tick %llu): HP %.0f/%.0f, Armor %.0f/%.0f, Overdrive=%s, Risk=%s, Special=%s",
                               wNum, static_cast<unsigned long long>(wTick), logGs.player.health,
                               logGs.player.healthMax, logGs.player.armor, logGs.player.armorMax,
                               logGs.overdrive.active ? "ON" : "OFF", waveRiskLabel(logGs.waves.riskActive),
                               specialWaveLabel(logGs.waves.specialActive));
                } else if (ev.kind == EventKind::OverdriveEngaged) {
                    a.log.line("Overdrive engaged at Wave %d (kind=%d, tick %llu)",
                               static_cast<int>(std::lround(ev.strength)), ev.value,
                               static_cast<unsigned long long>(wTick));
                } else if (ev.kind == EventKind::ChaosMutatorAnnounce) {
                    const ChaosMutator m0 = static_cast<ChaosMutator>(ev.value & 0xFF);
                    const ChaosMutator m1 = static_cast<ChaosMutator>((ev.value >> 8) & 0xFF);
                    a.log.line("Chaos Mutators (Wave %d, tick %llu): [%s]", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick), formatMutatorsText({m0, m1}).c_str());
                } else if (ev.kind == EventKind::MidWaveEventStart) {
                    a.log.line("Mid-Wave Event START (Wave %d, tick %llu): %s (%.1f s)", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick),
                               midWaveEventName(static_cast<MidWaveEvent>(ev.value)), ev.strength);
                } else if (ev.kind == EventKind::MidWaveEventEnd) {
                    a.log.line("Mid-Wave Event END (Wave %d, tick %llu): %s", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick),
                               midWaveEventName(static_cast<MidWaveEvent>(ev.value)));
                } else if (ev.kind == EventKind::UpgradePicked && (!f.coopInGame || ev.player == ownHudSlot)) {
                    const RunUpgrade upg = static_cast<RunUpgrade>(ev.value & 0xFF);
                    const int tier = (ev.value >> 8) & 0xFF;
                    a.log.line("Run-Upgrade picked (tick %llu): %s T%d", static_cast<unsigned long long>(wTick),
                               runUpgradeName(upg), tier);
                } else if (ev.kind == EventKind::MysteryCrateResult) {
                    a.log.line("Mystery Crate resolved (Wave %d, tick %llu, slot %d): %s", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick), static_cast<int>(ev.player),
                               mysteryOutcomeLabel(static_cast<MysteryOutcome>(ev.value)));
                } else if (ev.kind == EventKind::DuelStart) {
                    const DuelKind dk = static_cast<DuelKind>(ev.value & 0xFF);
                    const DuelReward dr = static_cast<DuelReward>((ev.value >> 8) & 0xFF);
                    a.log.line("Duel START (Wave %d, tick %llu): %s -> Reward: %s", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick), duelKindName(dk), duelRewardName(dr));
                } else if (ev.kind == EventKind::DuelEnd) {
                    const DuelReward dr = static_cast<DuelReward>(ev.value & 0xFF);
                    const bool won = (ev.value & 256) != 0;
                    a.log.line("Duel END (Wave %d, tick %llu): won=%s, reward=%s, winnerSlot=%d", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick), won ? "yes" : "no", duelRewardName(dr),
                               static_cast<int>(ev.player));
                } else if (ev.kind == EventKind::TacticalNukeDetonate) {
                    a.log.line("Tactical Nuke DETONATED (Wave %d, tick %llu): %d hostiles vaporized",
                               logGs.waves.wave, static_cast<unsigned long long>(wTick), ev.value);
                } else if (ev.kind == EventKind::VexAnnounce) {
                    a.log.line("Commander VEX incoming (Wave %d, tick %llu)", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick));
                } else if (ev.kind == EventKind::VexPhaseChange) {
                    a.log.line("Commander VEX Phase %d (Wave %d, tick %llu)", ev.value, logGs.waves.wave,
                               static_cast<unsigned long long>(wTick));
                } else if (ev.kind == EventKind::VexDefeated) {
                    a.log.line("Commander VEX defeated (Wave %d, tick %llu)", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick));
                } else if (f.coopInGame && (ev.kind == EventKind::PlayerDeath || ev.kind == EventKind::PlayerDowned) &&
                           (ev.player < 0 || ev.player == ownHudSlot)) {
                    a.log.line("Co-op %s (Wave %d, tick %llu): cause=%s, Mutators=[%s], MidEvent=%s",
                               ev.kind == EventKind::PlayerDowned ? "DOWNED" : "DEATH", logGs.waves.wave,
                               static_cast<unsigned long long>(wTick),
                               downedCauseName(static_cast<DownedCause>(ev.value)),
                               formatMutatorsText(logGs.overdrive.mutators).c_str(),
                               midWaveEventName(logGs.overdrive.midWaveEvent));
                    a.log.save(a.output + "/protokoll.txt");
                }

                if (f.coopInGame && ev.player >= 0 && ev.player != ownHudSlot &&
                           (ev.kind == EventKind::UavActive || ev.kind == EventKind::OverdriveActive ||
                            (ev.kind == EventKind::MortarIncoming && ev.strength >= 0.99f))) {
                    a.banner.lastTeamStreakTime = tickTime;
                    a.banner.lastTeamStreakKind = ev.kind == EventKind::UavActive ? 0 : (ev.kind == EventKind::MortarIncoming ? 1 : 2);
                } else if (f.coopInGame && ev.player >= 0 && ev.player != ownHudSlot &&
                           (ev.kind == EventKind::JammerPulseIncoming || ev.kind == EventKind::NapalmCall ||
                            ev.kind == EventKind::PlayerSentryDeploy || ev.kind == EventKind::HunterDroneLaunch ||
                            ev.kind == EventKind::SuitOn ||
                            (ev.kind == EventKind::K9Bark && ev.value == 1))) {
                    // Team notification "X activated ..." for the new killstreaks.
                    a.banner.lastTeamStreakTime = tickTime;
                    a.banner.lastTeamStreakKind = static_cast<int>(
                        ev.kind == EventKind::JammerPulseIncoming  ? KillstreakKind::JammerPulse
                        : ev.kind == EventKind::NapalmCall      ? KillstreakKind::Napalm
                        : ev.kind == EventKind::PlayerSentryDeploy ? KillstreakKind::PlayerSentry
                        : ev.kind == EventKind::HunterDroneLaunch  ? KillstreakKind::HunterDrones
                        : ev.kind == EventKind::K9Bark             ? KillstreakKind::K9Unit
                                                                   : KillstreakKind::JuggernautSuit);
                    std::string caller;
                    if (ev.player < MAX_COOP_PLAYERS) {
                        caller = a.coop->lobby().players[static_cast<std::size_t>(ev.player)].name;
                    }
                    if (caller.empty()) {
                        for (const TeammateState& tm : a.world->state().game.teammates) {
                            if (tm.slot == ev.player && !tm.name.empty()) {
                                caller = tm.name;
                                break;
                            }
                        }
                    }
                    a.banner.lastTeamStreakName = caller.empty() ? (Tw("Player ") + std::to_string(ev.player + 1)) : caller;
                } else if (f.coopInGame && ev.kind == EventKind::FriendlyFireHit && ev.player == ownHudSlot) {
                    a.banner.lastFfTime = tickTime;
                    a.banner.lastFfVictim = (ev.value & 32) != 0;
                    a.banner.lastFfDowned = (ev.value & 16) != 0;
                    const int otherSlot = ev.value & 0x0F;
                    std::string otherName;
                    if (otherSlot >= 0 && otherSlot < MAX_COOP_PLAYERS) {
                        otherName = a.coop->lobby().players[static_cast<std::size_t>(otherSlot)].name;
                    }
                    if (otherName.empty()) {
                        for (const TeammateState& tm : a.world->state().game.teammates) {
                            if (tm.slot == otherSlot && !tm.name.empty()) {
                                otherName = tm.name;
                                break;
                            }
                        }
                    }
                    a.banner.lastFfName = otherName.empty() ? (Tw("Player ") + std::to_string(otherSlot + 1)) : otherName;
                }
            }
        }
        if (const Game* gm = a.world->game()) {
            if (const DeathDamageSummary* dr = gm->lastDeathSummary(); dr && dr->seq != a.lastLoggedDeathSeq) {
                a.lastLoggedDeathSeq = dr->seq;
                logDeathDamageSummary(a, *dr, a.world->state().tick);
                a.log.save(a.output + "/protokoll.txt");
                if (a.o.record && !f.coopInGame && !a.recording.ticks.empty()) {
                    if (saveRecording(a.recording, a.output + "/recording.txt")) {
                        a.recordingSavedThisSession = true;
                        a.log.line("Recording saved on %s: %s (%zu ticks)", dr->fatalDownedOnly ? "down" : "death",
                                   (a.output + "/recording.txt").c_str(), a.recording.ticks.size());
                        a.log.save(a.output + "/protokoll.txt");
                    }
                }
            }
        }
        if (a.audioOn) {
            for (const EffectSound& s : a.effects->sounds()) {
                const bool occluded = s.sound == SoundId::BulletWhizz ? false : isSoundOccluded(a.world->blocks(), listenerTick, s.pos);
                a.audio->play(s.sound, &s.pos, s.volume, s.pitch, s.delay, occluded);
            }
        }
        // Record XP, level, camo patterns, and challenges (only in offline mode or local server without account;
        // in online account mode, only the server records and syncs via ProgressSync).
        if (a.progressOn && !(f.coopInGame && (a.coop->allUnlocked() || a.coop->withAccount())) && isWaveScene(a.world->scene()) &&
            a.world->game()) {
            for (const ProgressEvent& pe : a.world->game()->progressEvents()) {
                for (const ProgressNotice& m : recordProgressEvent(a.progress, *a.values, pe)) {
                    a.roundMessages.push_back(m.text);
                    a.ui.toasts.push_back(makeToast(m, f.runtime));
                    a.log.line("Progress (Tick %llu): %s", static_cast<unsigned long long>(a.world->state().tick),
                               m.text.c_str());
                    if (a.audioOn) {
                        const bool levelUp = m.kind == ProgressNotice::Kind::PlayerLevel ||
                                             m.kind == ProgressNotice::Kind::WeaponLevel;
                        const SoundId s = levelUp ? SoundId::LevelUp : SoundId::Medal;
                        a.audio->play(s, nullptr, levelUp ? 0.90f : 0.85f);
                    }
                }
            }
            const WavePhase nowPhase = a.world->state().game.waves.phase;
            if (nowPhase != a.progressPhase) {
                if (nowPhase == WavePhase::Break) a.saveProgressNow("after wave");
                if (nowPhase == WavePhase::End) a.finishRound("End of round");
                a.progressPhase = nowPhase;
            }
        }
        for (const Event& ev : a.world->events()) {
            if (ev.kind == EventKind::Explosion && a.stats.explosionTicks.size() < 12) {
                a.stats.explosionTicks.push_back(a.world->state().tick);
            }
            if (ev.kind == EventKind::SmokeStart && a.stats.smokeTicks.size() < 12) {
                a.stats.smokeTicks.push_back(a.world->state().tick);
            }
            if (ev.kind == EventKind::Kill && a.stats.killTicks.size() < 12) {
                a.stats.killTicks.push_back(a.world->state().tick);
                a.stats.killPositions.push_back(ev.pos);
            }
            if (ev.kind == EventKind::PlayerDeath) ++a.stats.deaths;
        }

        const long long newTick = static_cast<long long>(a.world->state().tick);
        if (newTick == a.o.screenshotTick) {
            f.screenshotNow = true;
            break; // draw this exact tick without an intermediate frame
        }
        if (a.o.endTick >= 0 && newTick >= a.o.endTick) a.done = true;
        if (a.playback && a.o.endTick < 0 && a.world->state().tick >= a.playback->ticks.size()) a.done = true;
    }
}

} // namespace milly::main_internal
