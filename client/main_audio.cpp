// Sound event playback for the main client:
// weapon shot sounds, wall occlusion, room reverb, ambient base, per-tick event sounds,
// low-health heartbeat/muffle decision, and per-frame audio updates.
#include "client/main_internal.h"

#include "client/audio_extras.h"
#include "client/coop_client.h"
#include "client/effects.h"
#include "client/options.h"
#include "core/tick.h"

#include <algorithm>
#include <cmath>

namespace milly::main_internal {

namespace {

bool isBossType(EnemyType t) {
    return t == EnemyType::Juggernaut || t == EnemyType::Pyro || t == EnemyType::Phantom ||
           t == EnemyType::Technician || t == EnemyType::CommanderVex;
}

int findNearestBoss(const std::vector<SoldierState>& soldiers, Vec3 pos, EnemyType type, float maxDist) {
    int best = -1;
    float bestDist = maxDist;
    for (std::size_t i = 0; i < soldiers.size(); ++i) {
        const SoldierState& e = soldiers[i];
        if (!e.alive || e.dummy || e.type != type) continue;
        const float d = length((e.figure.pos + Vec3{0.0f, 1.0f, 0.0f}) - pos);
        if (d < bestDist) {
            bestDist = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

bool isBossNearby(const std::vector<SoldierState>& soldiers, Vec3 pos, float maxDist) {
    for (const SoldierState& e : soldiers) {
        if (!e.alive || e.dummy || !isBossType(e.type)) continue;
        if (length((e.figure.pos + Vec3{0.0f, 1.0f, 0.0f}) - pos) < maxDist) return true;
    }
    return false;
}

constexpr float STREAK_LEAD_DELAY_SEC = 0.12f;
constexpr float STREAK_ROLLUP_STEP_SEC = 0.048f;
constexpr float STREAK_RECORD_CHIME_TAIL_SEC = 0.110f;
constexpr float STREAK_RECORD_CHIME_PITCH = 1.33f;

struct PendingStreakChime {
    float remainingSec = 0.0f;
    int kills = 0;
    float volume = 1.0f;
    bool playLayer = false;
    bool isRecordChime = false;
};

struct StreakRollupState {
    const Audio* owner = nullptr;
    std::vector<PendingStreakChime> pending;

    void reset(const Audio* audioOwner = nullptr) {
        owner = audioOwner;
        pending.clear();
    }
};

StreakRollupState g_streakRollup;

void playStreakSoundNow(Audio& audio, int kills, float volume, float delay, bool withLayer) {
    audio.play(SoundId::Streak, nullptr, volume, streakPitch(kills), delay);
    if (withLayer) {
        const SoundId layer = streakLayerSound(kills);
        if (layer != SoundId::COUNT) {
            audio.play(layer, nullptr, 1.0f, 1.0f, delay);
        }
    }
}

void stopStreakSounds(Audio& audio) {
    g_streakRollup.reset(&audio);
    audio.stop(SoundId::Streak);
    audio.stop(SoundId::StreakTierMid);
    audio.stop(SoundId::StreakTierHigh);
    audio.stop(SoundId::StreakTierMythic);
}

} // namespace

// Own weapon shot sound, with or without suppressor.
SoundId shotSound(std::uint8_t weapon, bool suppressed) {
    switch (weaponArchetype(static_cast<WeaponClass>(weapon))) {
    case WeaponClass::Smg: return suppressed ? SoundId::ShotSmgSuppressed : SoundId::ShotSmg;
    case WeaponClass::Shotgun: return suppressed ? SoundId::ShotShotgunSuppressed : SoundId::ShotShotgun;
    case WeaponClass::Pistol: return suppressed ? SoundId::ShotPistolSuppressed : SoundId::ShotPistol;
    case WeaponClass::Sniper: return suppressed ? SoundId::ShotSniperSuppressed : SoundId::ShotSniper;
    case WeaponClass::Lmg: return suppressed ? SoundId::ShotLmgSuppressed : SoundId::ShotLmg;
    case WeaponClass::GrenadeLauncher: return SoundId::ShotGrenadeLauncher;
    case WeaponClass::Dmr: return suppressed ? SoundId::ShotDmrSuppressed : SoundId::ShotDmr;
    case WeaponClass::AssaultRifleSilenced: return SoundId::ShotVal;
    case WeaponClass::Deagle: return suppressed ? SoundId::ShotDeagleSuppressed : SoundId::ShotDeagle;
    case WeaponClass::Revolver: return SoundId::ShotRevolver;
    case WeaponClass::Aa12: return suppressed ? SoundId::ShotAa12Suppressed : SoundId::ShotAa12;
    case WeaponClass::P90: return suppressed ? SoundId::ShotP90Suppressed : SoundId::ShotP90;
    case WeaponClass::Vector: return suppressed ? SoundId::ShotVectorSuppressed : SoundId::ShotVector;
    case WeaponClass::Crossbow: return SoundId::ShotCrossbow;
    case WeaponClass::Rpg: return SoundId::ShotRpg;
    case WeaponClass::Flamethrower: return SoundId::ShotFlamethrower;
    case WeaponClass::ScarH: return suppressed ? SoundId::ShotScarHSuppressed : SoundId::ShotScarH;
    case WeaponClass::Browning725: return suppressed ? SoundId::ShotBrowning725Suppressed : SoundId::ShotBrowning725;
    case WeaponClass::Kar98k: return suppressed ? SoundId::ShotKar98kSuppressed : SoundId::ShotKar98k;
    case WeaponClass::Mk14Ebr: return suppressed ? SoundId::ShotMk14EbrSuppressed : SoundId::ShotMk14Ebr;
    case WeaponClass::FnFal: return suppressed ? SoundId::ShotFnFalSuppressed : SoundId::ShotFnFal;
    case WeaponClass::BarrettM82: return suppressed ? SoundId::ShotBarrettM82Suppressed : SoundId::ShotBarrettM82;
    case WeaponClass::PkpPecheneg: return suppressed ? SoundId::ShotPkpPechenegSuppressed : SoundId::ShotPkpPecheneg;
    case WeaponClass::Mg4: return suppressed ? SoundId::ShotMg4Suppressed : SoundId::ShotMg4;
    case WeaponClass::AssaultRifle: break;
    }
    return suppressed ? SoundId::ShotSuppressed : SoundId::Shot;
}

// Check whether a map wall lies between the listener and the sound source.
bool isSoundOccluded(const std::vector<Block>& blocks, Vec3 listener, Vec3 pos) {
    const Vec3 diff = pos - listener;
    const float dist = length(diff);
    if (dist < 0.8f) return false;
    const Vec3 dir = diff * (1.0f / dist);
    const float maxDist = dist - 0.35f;
    for (const Block& b : blocks) {
        if (b.kind == BlockKind::Marker) continue;
        // Fast sphere pre-check
        const float r = 0.5f * length(b.size) + 0.1f;
        const Vec3 toBlock = b.center - listener;
        const float proj = dot(toBlock, dir);
        if (proj < -r || proj > maxDist + r) continue;
        const float d = rayHitsBox(listener, dir, b.modelMatrix());
        if (d > 0.25f && d < maxDist) return true;
    }
    return false;
}

// Room reverb amount by environment (hall strong, office/containers medium, open area dry).
float roomReverbAmount(Scene scene, const std::vector<Block>& blocks, Vec3 eye) {
    if (isWaveScene(scene)) {
        // Large hall in the north: x -24..16, z -39..-15, height 9 m
        if (eye.x >= -24.2f && eye.x <= 16.2f && eye.z >= -39.2f && eye.z <= -14.8f && eye.y < 9.2f) return 0.50f;
        // Office building in the west: x -54..-30, z -24..-8, roof height 6.8 m
        if (eye.x >= -54.2f && eye.x <= -29.8f && eye.z >= -24.2f && eye.z <= -7.8f && eye.y < 6.8f) return 0.32f;
        // Container yard in the east: x 28..60, z -32..10, between containers
        if (eye.x >= 28.0f && eye.x <= 60.0f && eye.z >= -32.0f && eye.z <= 10.0f && eye.y < 5.8f) return 0.24f;
        return 0.05f;
    }
    // General short geometry probe for test map & firing range (5 directions up to 10 m)
    const Vec3 dirs[5] = {{0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}};
    int walls = 0;
    for (const Vec3& dir : dirs) {
        for (const Block& b : blocks) {
            if (b.kind == BlockKind::Marker || b.kind == BlockKind::Floor) continue;
            const float d = rayHitsBox(eye, dir, b.modelMatrix());
            if (d > 0.2f && d < 10.0f) {
                ++walls;
                break;
            }
        }
    }
    return std::clamp(0.05f + 0.055f * static_cast<float>(walls), 0.05f, 0.32f);
}

// Ambient base by zone (wind, distant industrial hum, hall drone). Never silence.
void ambientZones(Scene scene, Vec3 eye, float* wind, float* industrial, float* hall) {
    if (isWaveScene(scene)) {
        // Large hall in the north
        if (eye.x >= -24.2f && eye.x <= 16.2f && eye.z >= -39.2f && eye.z <= -14.8f && eye.y < 9.2f) {
            *wind = 0.05f;
            *industrial = 0.18f;
            *hall = 0.90f;
            return;
        }
        // Office building in the west
        if (eye.x >= -54.2f && eye.x <= -29.8f && eye.z >= -24.2f && eye.z <= -7.8f && eye.y < 6.8f) {
            *wind = 0.08f;
            *industrial = 0.22f;
            *hall = 0.65f;
            return;
        }
        // Container yard in the east
        if (eye.x >= 28.0f && eye.x <= 60.0f && eye.z >= -32.0f && eye.z <= 10.0f && eye.y < 5.8f) {
            *wind = 0.45f;
            *industrial = 0.80f;
            *hall = 0.10f;
            return;
        }
        *wind = 0.85f;
        *industrial = 0.55f;
        *hall = 0.0f;
        return;
    }
    *wind = 0.60f;
    *industrial = 0.20f;
    *hall = 0.0f;
}

// Play all sound events for a single tick.
// coopOwnSlot >= 0: other players' shots are played 3D-spatially at e.pos.
void playEvents(Audio& audio, const World& world, Vec3 listenerPos, PitchJitter& jitter, AudioTickState& ts,
                int coopOwnSlot, bool allPlatesBroken) {
    ++ts.tick;
    if (g_streakRollup.owner != &audio) g_streakRollup.reset(&audio);
    const std::uint64_t worldTick = world.state().tick;
    if (worldTick < ts.lastWorldTick) {
        ts.bossTrackers.clear();
        ts.lastBossCallTick = -600;
        stopStreakSounds(audio);
    }
    ts.lastWorldTick = worldTick;

    const std::vector<Block>& blocks = world.blocks();
    auto occluded = [&](const Vec3& pos) { return isSoundOccluded(blocks, listenerPos, pos); };

    if (hasGameRules(world.scene())) {
        const std::vector<SoldierState>& soldiers = world.state().game.soldiers;
        if (ts.bossTrackers.size() != soldiers.size()) ts.bossTrackers.resize(soldiers.size());
        for (std::size_t i = 0; i < soldiers.size(); ++i) {
            const SoldierState& e = soldiers[i];
            BossVoiceTracker& m = ts.bossTrackers[i];
            if (e.type != m.type) {
                m = BossVoiceTracker{};
                m.type = e.type;
            }
            if (!isBossType(e.type) || e.dummy) {
                m.alive = e.alive;
                continue;
            }
            const Vec3 headPos = e.figure.pos + Vec3{0.0f, 1.75f, 0.0f};
            if (m.alive && !e.alive) {
                // VEX death goes through EventKind::VexDefeated; the 4 mini-bosses report their death here.
                if (e.type == EnemyType::Juggernaut) {
                    audio.play(SoundId::BossJuggernautDeath, &headPos, 1.0f, 1.0f, 0.02f, occluded(headPos));
                } else if (e.type == EnemyType::Pyro) {
                    audio.play(SoundId::BossPyroDeath, &headPos, 1.0f, 1.0f, 0.02f, occluded(headPos));
                } else if (e.type == EnemyType::Phantom) {
                    audio.play(SoundId::BossPhantomDeath, &headPos, 1.0f, 1.0f, 0.02f, false);
                } else if (e.type == EnemyType::Technician) {
                    audio.play(SoundId::BossTechnicianDeath, &headPos, 1.0f, 1.0f, 0.02f, occluded(headPos));
                }
                m.alive = false;
                m.spawnSpoken = false;
                continue;
            }
            if (e.alive) {
                if (e.type != EnemyType::CommanderVex && !m.spawnSpoken &&
                    (e.figure.aim > 0.25f || length(e.figure.pos - listenerPos) < 30.0f)) {
                    m.spawnSpoken = true;
                    m.lastCallTick = ts.tick;
                    ts.lastBossCallTick = ts.tick;
                    if (e.type == EnemyType::Juggernaut) {
                        audio.play(SoundId::BossJuggernautSpawn, &headPos, 1.0f, 1.0f, 0.25f, occluded(headPos));
                    } else if (e.type == EnemyType::Pyro) {
                        audio.play(SoundId::BossPyroSpawn, &headPos, 1.0f, 1.0f, 0.05f, occluded(headPos));
                    } else if (e.type == EnemyType::Phantom) {
                        audio.play(SoundId::BossPhantomSpawn, &headPos, 1.0f, 1.0f, 0.05f, false);
                    } else if (e.type == EnemyType::Technician) {
                        audio.play(SoundId::BossTechnicianSpawn, &headPos, 1.0f, 1.0f, 0.05f, occluded(headPos));
                    }
                } else if (e.type == EnemyType::Juggernaut && e.figure.aim >= 0.58f && m.lastStop < 0.58f &&
                           ts.tick - m.lastCallTick >= 420 && ts.tick - ts.lastBossCallTick >= 90) {
                    audio.play(SoundId::BossJuggernautMinigun, &headPos, 1.0f, 1.0f, 0.08f, occluded(headPos));
                    m.lastCallTick = ts.tick;
                    ts.lastBossCallTick = ts.tick;
                }
                m.alive = true;
                m.lastStop = e.figure.aim;
            }
        }
    }

    const std::vector<Event>& events = world.events();
    // Check whether an armored body hit or an own hitscan shot occurred this tick.
    bool armorHitInTick = false;
    bool ownShotInTick = false;
    for (const Event& e : events) {
        if (e.kind == EventKind::EnemyHit && (e.value & 1) != 0) armorHitInTick = true;
        const bool isOther = coopOwnSlot >= 0 && e.player >= 0 && e.player != coopOwnSlot;
        if (!isOther && (e.kind == EventKind::Shot || e.kind == EventKind::ShotSuppressed ||
                         e.kind == EventKind::ShotgunShot || e.kind == EventKind::MinigunShot ||
                         e.kind == EventKind::PeaShooterShot)) {
            ownShotInTick = true;
        }
    }
    // Pseudo bullet travel-time audio offset (28-45 ms) so hit feedback lands right after the muzzle crack
    // instead of being masked on the exact same PCM sample (gameplay stays instant hitscan).
    auto hitAudioDelay = [&](const Event& ev) -> float {
        if (!ownShotInTick) return ev.delay;
        const float dist = length(ev.pos - listenerPos);
        const float travel = std::clamp(0.028f + dist * 0.0004f, 0.028f, 0.045f);
        return ev.delay + travel;
    };

    // Subtle 1st-person stereo pan for Akimbo shots and dry-fire clicks (-left / +right in miniaudio).
    constexpr float AKIMBO_STEREO_PAN = 0.26f;
    auto akimboPan = [](int eventValue) -> float {
        if ((eventValue & EVENT_HAND_AKIMBO) == 0) return 0.0f;
        return (eventValue & EVENT_HAND_LEFT) != 0 ? -AKIMBO_STEREO_PAN : AKIMBO_STEREO_PAN;
    };

    int medalsInTick = 0; // Stagger multiple medals in the same tick sequentially rather than overlapping
    std::vector<int> streakKillsInTick;
    float streakMinDelay = 0.0f;
    bool hasStreakInTick = false;
    bool restartedInTick = false;
    for (const Event& e : events) {
        const bool otherPlayer = coopOwnSlot >= 0 && e.player >= 0 && e.player != coopOwnSlot;
        switch (e.kind) {
        case EventKind::TestSound: audio.play(SoundId::TestTone, &e.pos); break;
        case EventKind::Shot: {
            constexpr float OWN_SHOT_GAIN = 0.68f;
            const float volVar = 0.96f + (jitter.pitch(0.04f) - 1.0f);
            if (otherPlayer) {
                audio.play(shotSound(e.weapon, false), &e.pos, volVar, jitter.pitch(0.035f), e.delay,
                           occluded(e.pos));
                break;
            }
            const float pan = akimboPan(e.value);
            const bool salvoBoom = actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Browning725) && world.weapon() &&
                                   world.weapon()->doubleSalvo;
            const float gainMult = salvoBoom ? 1.14f : 1.0f;
            const float pitchMult = salvoBoom ? 0.89f : 1.0f;
            audio.play(shotSound(e.weapon, false), nullptr, volVar * OWN_SHOT_GAIN * gainMult,
                       jitter.pitch(0.035f) * pitchMult, e.delay, false, pan);
            // Last rounds in the magazine sound more metallic so the player hears it running low.
            if (hasGameRules(world.scene())) {
                const GameState& gs = world.state().game;
                const WeaponState& ws =
                    (gs.player.bledOut && gs.spectator.active) ? gs.spectator.weapon : gs.weapon;
                const int handAmmo =
                    ((e.value & EVENT_HAND_AKIMBO) != 0 && (e.value & EVENT_HAND_LEFT) != 0) ? ws.ammoLeft : ws.ammo;
                const int threshold = std::max(2, ws.magazine / 5);
                if (ws.magazine >= 5 && handAmmo <= threshold) {
                    const float progress =
                        1.0f - static_cast<float>(std::max(handAmmo, 0)) / static_cast<float>(threshold);
                    audio.play(SoundId::MagLow, nullptr, 0.24f + 0.36f * progress, 0.95f + 0.18f * progress,
                               e.delay + 0.008f, false, pan);
                }
            }
            break;
        }
        case EventKind::DryFire:
            if (!otherPlayer) {
                audio.play(SoundId::DryFire, nullptr, 1.0f, 1.0f, e.delay, false, akimboPan(e.value));
            }
            break;
        case EventKind::ReloadStart: {
            const WeaponClass wc = static_cast<WeaponClass>(e.weapon);
            const bool single = world.weapon() && world.weapon()->weaponClass == wc && world.weapon()->singleReload &&
                                (e.value & EVENT_RELOAD_AKIMBO) == 0;
            if (isPistol(wc) && !single) audio.play(SoundId::ReloadPistol);
            else if (!actsLike(wc, WeaponClass::Shotgun) && !single) audio.play(SoundId::Reload);
            break;
        }
        case EventKind::ReloadEnd: break;
        case EventKind::Impact:
            // Impacts are triggered material-dependently (concrete, metal, wood + ricochet) via effects.
            break;
        case EventKind::HitBody: {
            const float d = hitAudioDelay(e);
            audio.play(armorHitInTick ? SoundId::HitmarkerArmor : SoundId::Hitmarker, nullptr, 1.0f,
                       jitter.pitch(0.03f), d);
            // Brief Sfx micro-ducking (~55 ms, -2.2 dB) right as the hitmarker lands so it cuts cleanly through gunfire.
            if (ownShotInTick) audio.triggerDuck(0.055f, 0.78f, false, d);
            audio.play(SoundId::HitBody, &e.pos, 0.75f, jitter.pitch(0.10f), d, occluded(e.pos));
            break;
        }
        case EventKind::HitHead: {
            const float d = hitAudioDelay(e);
            audio.play(SoundId::Headshot, nullptr, 1.0f, jitter.pitch(0.025f), d);
            break;
        }
        case EventKind::Kill: {
            // Automated Fortress turret kills suppress the loud 2D personal kill-confirm sound.
            if ((e.value & EVENT_KILL_SILENT) == 0) {
                const float killDelay = hitAudioDelay(e);
                const int activeStreak = (!otherPlayer && hasGameRules(world.scene())) ? world.state().game.hud.streak : 0;
                const float streakPitchBoost = 1.0f + static_cast<float>(std::min(std::max(activeStreak, 0), 8)) * 0.01f;
                audio.play((e.value & EVENT_KILL_HEADSHOT) != 0 ? SoundId::HeadshotKill : SoundId::Kill, nullptr, 1.0f,
                           jitter.pitch(0.02f) * streakPitchBoost, killDelay);
            }
            // If another living enemy is nearby, play a radio callout shortly after ("Man down!", etc.).
            if (hasGameRules(world.scene()) && ts.tick - ts.lastCombatRadioTick >= 330) {
                float nearest = 26.0f;
                const SoldierState* caller = nullptr;
                for (const SoldierState& s : world.state().game.soldiers) {
                    if (!s.alive || s.dummy || isBossType(s.type)) continue;
                    const float d = length(s.figure.pos - e.pos);
                    if (d > 0.8f && d < nearest) {
                        nearest = d;
                        caller = &s;
                    }
                }
                if (caller) {
                    const Vec3 callPos = caller->figure.pos + Vec3{0.0f, 1.55f, 0.0f};
                    audio.play(SoundId::EnemyRadioCombat, &callPos, 0.95f, jitter.pitch(0.03f), 0.35f,
                               occluded(callPos));
                    ts.lastCombatRadioTick = ts.tick;
                }
            }
            break;
        }
        case EventKind::EnemyShot:
            audio.play(SoundId::EnemyShot, &e.pos, 1.0f, jitter.pitch(0.05f), e.delay, occluded(e.pos));
            break;
        case EventKind::Footstep:
            audio.play(SoundId::Footstep, nullptr, 0.35f + 0.45f * e.strength, jitter.pitch(0.08f));
            if (e.strength > 0.78f && (++ts.sprintStepCounter % 2 == 0)) {
                audio.play(SoundId::ClothSprint, nullptr, 0.55f, jitter.pitch(0.07f));
            }
            break;
        case EventKind::Jump:
            audio.play(SoundId::Footstep, nullptr, 0.5f, 1.15f);
            audio.play(SoundId::ClothSprint, nullptr, 0.65f, 1.08f);
            break;
        case EventKind::Land:
            audio.play(SoundId::Land, nullptr, 0.4f + 0.6f * e.strength, jitter.pitch(0.06f));
            break;
        case EventKind::SlideStart:
            audio.play(SoundId::Slide, nullptr, 0.90f, jitter.pitch(0.05f));
            break;
        case EventKind::Mantle:
            audio.play(SoundId::Footstep, nullptr, 0.7f, 0.8f);
            audio.play(SoundId::ClothSprint, nullptr, 0.85f, 0.92f);
            break;
        case EventKind::PlayerDamage: audio.play(SoundId::Damage, nullptr, 1.0f, jitter.pitch(0.08f)); break;
        case EventKind::PlayerDeath: audio.play(SoundId::Death); break;
        case EventKind::Restart:
            ts.bossTrackers.clear();
            ts.lastBossCallTick = -600;
            stopStreakSounds(audio);
            restartedInTick = true;
            break;
        case EventKind::ShotSuppressed: {
            constexpr float OWN_SHOT_GAIN = 0.68f;
            const float volVar = 0.96f + (jitter.pitch(0.04f) - 1.0f);
            if (otherPlayer) {
                audio.play(shotSound(e.weapon, true), &e.pos, volVar, jitter.pitch(0.04f), e.delay,
                           occluded(e.pos));
                break;
            }
            const float pan = akimboPan(e.value);
            audio.play(shotSound(e.weapon, true), nullptr, volVar * OWN_SHOT_GAIN, jitter.pitch(0.04f), e.delay, false,
                       pan);
            if (hasGameRules(world.scene())) {
                const GameState& gs = world.state().game;
                const WeaponState& ws =
                    (gs.player.bledOut && gs.spectator.active) ? gs.spectator.weapon : gs.weapon;
                const int handAmmo =
                    ((e.value & EVENT_HAND_AKIMBO) != 0 && (e.value & EVENT_HAND_LEFT) != 0) ? ws.ammoLeft : ws.ammo;
                const int threshold = std::max(2, ws.magazine / 5);
                if (ws.magazine >= 5 && handAmmo <= threshold) {
                    const float progress =
                        1.0f - static_cast<float>(std::max(handAmmo, 0)) / static_cast<float>(threshold);
                    audio.play(SoundId::MagLow, nullptr, 0.20f + 0.30f * progress, 0.95f + 0.18f * progress,
                               e.delay + 0.008f, false, pan);
                }
            }
            break;
        }
        case EventKind::ShotgunShot:
            audio.play(SoundId::ShotgunBlast, otherPlayer ? &e.pos : nullptr, otherPlayer ? 1.0f : 0.68f,
                       jitter.pitch(0.04f), e.delay, otherPlayer ? occluded(e.pos) : false);
            break;
        case EventKind::GrenadeLaunch:
            audio.play(SoundId::GrenadeLaunch, otherPlayer ? &e.pos : nullptr, otherPlayer ? 1.0f : 0.68f,
                       jitter.pitch(0.05f), 0.0f, otherPlayer ? occluded(e.pos) : false);
            break;
        case EventKind::Explosion:
            if (e.value == EXPLOSION_FORBIDDEN_MINIGUN) {
                audio.play(SoundId::Explosion, &e.pos, 0.30f, jitter.pitch(0.10f) * 1.28f, e.delay, occluded(e.pos));
            } else {
                audio.play(SoundId::Explosion, &e.pos, 1.0f, jitter.pitch(0.08f), 0.0f, occluded(e.pos));
            }
            break;
        case EventKind::FireModeSwitch: audio.play(SoundId::ToggleMode, nullptr, 1.0f, 1.0f); break;
        case EventKind::UnderbarrelSwitch: audio.play(SoundId::ToggleMode, nullptr, 1.0f, 0.7f); break;
        case EventKind::BipodDeploy: audio.play(SoundId::ToggleMode, nullptr, 0.7f, 0.55f); break;
        case EventKind::FootstepMetal:
            audio.play(SoundId::Footstep, nullptr, 0.25f + 0.35f * e.strength, jitter.pitch(0.08f));
            audio.play(SoundId::MetalStep, nullptr, 0.3f + 0.5f * e.strength, jitter.pitch(0.10f));
            if (e.strength > 0.78f && (++ts.sprintStepCounter % 2 == 0)) {
                audio.play(SoundId::ClothSprint, nullptr, 0.55f, jitter.pitch(0.07f));
            }
            break;
        case EventKind::EnemyFootstep:
            audio.play(SoundId::Footstep, &e.pos, 0.35f + 0.4f * e.strength, jitter.pitch(0.10f), 0.0f, occluded(e.pos));
            if (++ts.enemyStepCounter % 3 == 0) {
                audio.play(SoundId::EnemyGear, &e.pos, 0.55f + 0.35f * e.strength, jitter.pitch(0.08f), 0.02f,
                           occluded(e.pos));
            }
            break;
        case EventKind::EnemyShotgun:
            audio.play(SoundId::ShotgunBlast, &e.pos, 1.0f, jitter.pitch(0.05f) * 0.92f, e.delay, occluded(e.pos));
            break;
        case EventKind::EnemyMg:
            audio.play(SoundId::EnemyShot, &e.pos, 1.0f, jitter.pitch(0.04f) * 0.85f, e.delay, occluded(e.pos));
            break;
        case EventKind::EnemyLmg: // Juggernaut: M249
            audio.play(SoundId::ShotLmg, &e.pos, 1.0f, jitter.pitch(0.04f) * 0.94f, e.delay, occluded(e.pos));
            break;
        case EventKind::EnemySmg: // Infiltrator: suppressed SMG
            audio.play(SoundId::ShotSmgSuppressed, &e.pos, 1.0f, jitter.pitch(0.05f), e.delay, occluded(e.pos));
            break;
        case EventKind::EnemySniper:
            audio.play(SoundId::ShotSniper, &e.pos, 1.0f, jitter.pitch(0.03f) * 0.96f, e.delay, occluded(e.pos));
            break;
        case EventKind::EnemyGrenadeLauncher: // Grenadier: thump launch + grenade radio callout
            audio.play(SoundId::ShotGrenadeLauncher, &e.pos, 1.0f, jitter.pitch(0.04f), 0.0f, occluded(e.pos));
            if (length(e.pos - listenerPos) > 1.8f) {
                audio.play(SoundId::EnemyRadioGrenade, &e.pos, 1.0f, jitter.pitch(0.03f), 0.04f, occluded(e.pos));
                ts.lastCombatRadioTick = ts.tick;
            }
            break;
        case EventKind::EnemyKnife: // Infiltrator stab (value 1 = hit)
            audio.play(SoundId::Throw, &e.pos, 0.85f, jitter.pitch(0.08f) * 1.25f, 0.0f, occluded(e.pos));
            if (e.value == 1) audio.play(SoundId::KnifeHit, &e.pos, 0.75f, jitter.pitch(0.06f), 0.0f, occluded(e.pos));
            break;
        case EventKind::EnemyStepHeavy: // Juggernaut: deep, heavy, with rattling gear
            audio.play(SoundId::Footstep, &e.pos, 1.0f, jitter.pitch(0.05f) * 0.62f, 0.0f, occluded(e.pos));
            audio.play(SoundId::Land, &e.pos, 0.9f, jitter.pitch(0.05f) * 0.70f, 0.0f, occluded(e.pos));
            audio.play(SoundId::EnemyGear, &e.pos, 0.95f, jitter.pitch(0.06f) * 0.78f, 0.03f, occluded(e.pos));
            break;
        case EventKind::EnemyClose: // Warning chime: Infiltrator is very close (two short high tones)
            audio.play(SoundId::Detected, nullptr, 1.0f, 1.45f);
            audio.play(SoundId::Detected, nullptr, 0.9f, 1.75f, 0.11f);
            break;
        case EventKind::EnemyScream: // Bomber: battle cry (0 = AAAAAAAA, 1 = FOR OUR LEADER, 2 = fuse beep)
            if (e.value == 2) {
                audio.play(SoundId::BomberBeep, &e.pos, 1.0f, 1.0f, 0.0f, occluded(e.pos));
            } else if (e.value == 1) {
                audio.play(SoundId::BomberCall, &e.pos, 1.0f, jitter.pitch(0.05f), 0.0f, occluded(e.pos));
            } else {
                audio.play(SoundId::BomberScream, &e.pos, 1.0f, jitter.pitch(0.06f), 0.0f, occluded(e.pos));
            }
            break;
        case EventKind::EnemyPistol: // Shieldbearer fires pistol
            audio.play(SoundId::ShotPistol, &e.pos, 0.95f, jitter.pitch(0.05f) * 0.94f, e.delay,
                       occluded(e.pos));
            break;
        case EventKind::ShieldHit: // Bullet ricochets off ballistic shield plate
            audio.play(SoundId::ImpactMetal, &e.pos, 1.0f, jitter.pitch(0.06f) * 0.92f, 0.0f, occluded(e.pos));
            audio.play(SoundId::Ricochet, &e.pos, 0.55f, jitter.pitch(0.08f), 0.01f, occluded(e.pos));
            if (!otherPlayer) audio.play(SoundId::HitmarkerArmor, nullptr, 0.95f, jitter.pitch(0.03f) * 0.85f);
            break;
        case EventKind::ShieldWindowHit: // Glass viewport in shield hit (value 1 = shatters)
            if (e.value == 1) {
                audio.play(SoundId::PlateBreak, &e.pos, 1.0f, 1.35f, 0.0f, occluded(e.pos));
                audio.play(SoundId::HelmetHit, &e.pos, 0.90f, 1.25f, 0.02f, occluded(e.pos));
                if (!otherPlayer) audio.play(SoundId::HitmarkerArmor, nullptr, 1.0f, 1.25f);
            } else {
                audio.play(SoundId::HelmetHit, &e.pos, 0.90f, jitter.pitch(0.06f) * 1.18f, 0.0f, occluded(e.pos));
                if (!otherPlayer) audio.play(SoundId::HitmarkerArmor, nullptr, 0.95f, jitter.pitch(0.04f) * 1.12f);
            }
            break;
        case EventKind::KnifeSwing:
            if (otherPlayer) {
                audio.play(SoundId::Throw, &e.pos, 0.45f, jitter.pitch(0.08f) * 1.25f, 0.0f, occluded(e.pos));
            } else {
                audio.play(SoundId::Throw, nullptr, 0.50f, jitter.pitch(0.08f) * 1.25f);
            }
            break;
        case EventKind::KnifeHit:
            audio.play(SoundId::KnifeHit, &e.pos, 0.62f, jitter.pitch(0.06f), 0.0f, occluded(e.pos));
            audio.play(SoundId::HitBody, &e.pos, 0.48f, jitter.pitch(0.08f), 0.0f, occluded(e.pos));
            if (!otherPlayer) audio.play(SoundId::Hitmarker, nullptr, 0.85f, 1.0f);
            break;
        case EventKind::GrenadePin: audio.play(SoundId::GrenadePin, &e.pos, 1.0f, jitter.pitch(0.04f)); break;
        case EventKind::GrenadeThrow:
            audio.play(SoundId::Throw, &e.pos, 1.0f, jitter.pitch(0.08f), 0.0f, occluded(e.pos));
            if (!otherPlayer && length(e.pos - listenerPos) > 1.8f) {
                bool bossRadioPlayed = false;
                if (e.player < 0 && hasGameRules(world.scene())) {
                    const std::vector<SoldierState>& soldiers = world.state().game.soldiers;
                    const int pyroIdx = findNearestBoss(soldiers, e.pos, EnemyType::Pyro, 2.6f);
                    if (pyroIdx >= 0 && static_cast<std::size_t>(pyroIdx) < ts.bossTrackers.size()) {
                        BossVoiceTracker& m = ts.bossTrackers[static_cast<std::size_t>(pyroIdx)];
                        if (ts.tick - m.lastCallTick >= 240) {
                            audio.play(SoundId::BossPyroGrenade, &e.pos, 1.0f, 1.0f, 0.04f, occluded(e.pos));
                            m.lastCallTick = ts.tick;
                            ts.lastBossCallTick = ts.tick;
                        }
                        bossRadioPlayed = true;
                    } else {
                        const int techIdx = findNearestBoss(soldiers, e.pos, EnemyType::Technician, 2.6f);
                        if (techIdx >= 0 && static_cast<std::size_t>(techIdx) < ts.bossTrackers.size()) {
                            BossVoiceTracker& m = ts.bossTrackers[static_cast<std::size_t>(techIdx)];
                            if (ts.tick - m.lastCallTick >= 300) {
                                audio.play(SoundId::BossTechnicianEmp, &e.pos, 1.0f, 1.0f, 0.04f, occluded(e.pos));
                                m.lastCallTick = ts.tick;
                                ts.lastBossCallTick = ts.tick;
                            }
                            bossRadioPlayed = true;
                        }
                    }
                }
                if (!bossRadioPlayed) {
                    audio.play(SoundId::EnemyRadioGrenade, &e.pos, 1.0f, jitter.pitch(0.03f), 0.04f, occluded(e.pos));
                    ts.lastCombatRadioTick = ts.tick;
                }
            }
            break;
        case EventKind::GrenadeBounce:
            audio.play(SoundId::GrenadeBounce, &e.pos, 0.4f + 0.6f * e.strength, jitter.pitch(0.08f), 0.0f, occluded(e.pos));
            break;
        case EventKind::FlashBang:
            audio.play(SoundId::FlashBang, &e.pos, 1.0f, jitter.pitch(0.05f), 0.0f, occluded(e.pos));
            break;
        case EventKind::SmokeStart:
            audio.play(SoundId::SmokeHiss, &e.pos, 1.0f, jitter.pitch(0.05f), 0.0f, occluded(e.pos));
            break;
        case EventKind::PlateStart: audio.play(SoundId::PlateInsert, nullptr, 1.0f, jitter.pitch(0.05f)); break;
        case EventKind::PlateDone: audio.play(SoundId::ToggleMode, nullptr, 0.8f, 0.6f); break;
        case EventKind::PlateBreak:
            if (otherPlayer) break;
            if (!allPlatesBroken) audio.play(SoundId::PlateBreak, nullptr, 1.0f, jitter.pitch(0.06f));
            break;
        case EventKind::HelmetHit:
            audio.play(SoundId::HelmetHit, &e.pos, 1.0f, jitter.pitch(0.05f), 0.0f, occluded(e.pos));
            audio.play(SoundId::HitmarkerArmor, nullptr, 0.95f, jitter.pitch(0.03f));
            break;
        case EventKind::HelmetOff:
            audio.play(SoundId::HelmetHit, &e.pos, 1.0f, 0.75f, 0.0f, occluded(e.pos));
            if (hasGameRules(world.scene())) {
                const int jugIdx = findNearestBoss(world.state().game.soldiers, e.pos, EnemyType::Juggernaut, 2.6f);
                if (jugIdx >= 0 && static_cast<std::size_t>(jugIdx) < ts.bossTrackers.size()) {
                    audio.play(SoundId::BossJuggernautHelmet, &e.pos, 1.0f, 1.0f, 0.12f, occluded(e.pos));
                    ts.bossTrackers[static_cast<std::size_t>(jugIdx)].lastCallTick = ts.tick;
                    ts.lastBossCallTick = ts.tick;
                }
            }
            break;
        case EventKind::Pickup: audio.play(SoundId::Revive, nullptr, 1.0f, jitter.pitch(0.05f)); break;
        case EventKind::WaveStart: audio.play(SoundId::WaveStart); break;
        case EventKind::WaveEnd: audio.play(SoundId::StingerWave); break;
        case EventKind::Checkpoint: audio.play(SoundId::LevelUp, nullptr, 0.95f, 1.05f); break;
        case EventKind::RoundOver: audio.play(SoundId::StingerEnd); break;
        case EventKind::PvpRoundStart:
            // Countdown ticks (3, 2, 1) are played cleanly once-per-second in runTickLoop; GO (value == 0) plays WaveStart.
            if (e.value == 0) audio.play(SoundId::WaveStart);
            break;
        case EventKind::PvpOvertime: audio.play(SoundId::Detected, nullptr, 1.0f, 0.85f); break;
        case EventKind::PvpRoundEnd: audio.play(SoundId::StingerWave); break;
        case EventKind::PvpMatchEnd: audio.play(SoundId::StingerEnd); break;
        case EventKind::Spotted:
            audio.play(SoundId::Detected);
            if (ts.tick - ts.lastContactTick >= 150 &&
                (!hasGameRules(world.scene()) || !isBossNearby(world.state().game.soldiers, e.pos, 2.6f))) {
                const Vec3 callPos = e.pos + Vec3{0.0f, 1.55f, 0.0f};
                audio.play(SoundId::EnemyRadioContact, &callPos, 1.0f, jitter.pitch(0.03f), 0.05f, occluded(callPos));
                ts.lastContactTick = ts.tick;
            }
            break;
        case EventKind::PlayerFlashed: audio.play(SoundId::EarRing, nullptr, e.strength); break;
        case EventKind::Pump:
            if (actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Sniper) ||
                actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Kar98k)) {
                const bool kar = actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Kar98k);
                const float fireInterval =
                    (world.weapon() &&
                     (actsLike(world.weapon()->weaponClass, WeaponClass::Sniper) ||
                      actsLike(world.weapon()->weaponClass, WeaponClass::Kar98k)) &&
                     world.weapon()->fireRate > 1.0f)
                        ? (60.0f / world.weapon()->fireRate)
                        : (kar ? 0.88f : 1.0f);
                const float closeDelay = std::clamp(0.36f * fireInterval, 0.18f, 0.55f);
                audio.play(SoundId::RackBack, nullptr, 0.85f, jitter.pitch(0.04f) * (kar ? 1.18f : 1.10f));
                audio.play(SoundId::RackForward, nullptr, 0.95f, jitter.pitch(0.04f) * (kar ? 1.05f : 0.98f),
                           closeDelay);
                break;
            }
            audio.play(SoundId::PumpBack, nullptr, 1.0f, jitter.pitch(0.04f) * 0.85f);
            audio.play(SoundId::PumpForward, nullptr, 1.0f, jitter.pitch(0.04f) * 0.8f, 0.17f);
            break;
        case EventKind::ShellInsert: {
            const WeaponClass wc = static_cast<WeaponClass>(e.weapon);
            const float pitch = actsLike(wc, WeaponClass::GrenadeLauncher) ? 0.78f : (actsLike(wc, WeaponClass::Revolver) ? 1.14f : 1.0f);
            audio.play(SoundId::ShellInsert, nullptr, 1.0f, jitter.pitch(0.06f) * pitch);
            break;
        }
        case EventKind::Chamber: {
            const WeaponClass wc = static_cast<WeaponClass>(e.weapon);
            const float pitch = isPistol(wc)
                                    ? 1.18f
                                    : (actsLike(wc, WeaponClass::BarrettM82)
                                           ? 0.78f
                                           : ((actsLike(wc, WeaponClass::Lmg) || actsLike(wc, WeaponClass::PkpPecheneg))
                                                  ? 0.88f
                                                  : (actsLike(wc, WeaponClass::Mg4) ? 0.94f : 1.0f)));
            if (e.value == 0) audio.play(SoundId::RackBack, nullptr, 1.0f, jitter.pitch(0.04f) * pitch);
            else audio.play(SoundId::RackForward, nullptr, 1.0f, jitter.pitch(0.04f) * pitch);
            break;
        }
        case EventKind::WeaponDraw:
            audio.play(SoundId::WeaponDraw, nullptr, 1.0f, jitter.pitch(0.05f));
            audio.play(SoundId::ToggleMode, nullptr, 0.55f, 0.8f, 0.08f);
            break;
        case EventKind::ExitHole: break;
        case EventKind::HoldBreath: audio.play(SoundId::BreatheIn, nullptr, 0.85f); break;
        case EventKind::ReleaseBreath: audio.play(SoundId::BreatheOut, nullptr, e.value == 1 ? 1.0f : 0.65f, e.value == 1 ? 0.92f : 1.05f); break;
        case EventKind::Streak:
            if (!hasStreakInTick) {
                streakMinDelay = e.delay;
                hasStreakInTick = true;
            } else {
                streakMinDelay = std::min(streakMinDelay, e.delay);
            }
            streakKillsInTick.push_back(e.value);
            break;
        case EventKind::Medal:
            audio.play(SoundId::Medal, nullptr, 1.0f, 1.0f, e.delay + 0.28f + 0.16f * static_cast<float>(medalsInTick++));
            break;
        case EventKind::EnemyHit:
            if (hasGameRules(world.scene())) {
                const std::vector<SoldierState>& soldiers = world.state().game.soldiers;
                if ((e.value & 1) != 0) {
                    const int jugIdx = findNearestBoss(soldiers, e.pos, EnemyType::Juggernaut, 2.6f);
                    if (jugIdx >= 0 && static_cast<std::size_t>(jugIdx) < ts.bossTrackers.size()) {
                        BossVoiceTracker& m = ts.bossTrackers[static_cast<std::size_t>(jugIdx)];
                        if (ts.tick - m.lastCallTick >= 660 && ts.tick - ts.lastBossCallTick >= 120) {
                            const Vec3 headPos = soldiers[static_cast<std::size_t>(jugIdx)].figure.pos + Vec3{0.0f, 1.75f, 0.0f};
                            audio.play(SoundId::BossJuggernautCombat, &headPos, 1.0f, 1.0f, 0.03f, occluded(headPos));
                            m.lastCallTick = ts.tick;
                            ts.lastBossCallTick = ts.tick;
                        }
                    }
                }
                if ((e.value & (4 | 16)) == 0 && ts.tick - ts.lastPainTick >= 38 &&
                    !isBossNearby(soldiers, e.pos, 2.6f)) {
                    audio.play(SoundId::EnemyPain, &e.pos, 0.85f + 0.25f * e.strength, jitter.pitch(0.05f),
                               e.delay + 0.02f, occluded(e.pos));
                    ts.lastPainTick = ts.tick;
                }
            } else if ((e.value & (4 | 16)) == 0 && ts.tick - ts.lastPainTick >= 38) {
                audio.play(SoundId::EnemyPain, &e.pos, 0.85f + 0.25f * e.strength, jitter.pitch(0.05f),
                           e.delay + 0.02f, occluded(e.pos));
                ts.lastPainTick = ts.tick;
            }
            break;
        case EventKind::PlayerDowned: audio.play(SoundId::PlateBreak, nullptr, 1.0f, 0.72f); break;
        case EventKind::PlayerRevived: audio.play(SoundId::Medal, nullptr, 0.95f, 1.05f); break;
        case EventKind::PlayerBledOut: audio.play(SoundId::Death, nullptr, 0.9f); break;
        case EventKind::FriendlyFireHit:
            // Clear low warning tone for the shooter (victim already hears Damage / PlateBreak).
            if ((e.value & 32) == 0) {
                audio.play(SoundId::Detected, nullptr, 0.90f, (e.value & 16) ? 0.62f : 0.78f);
                if (e.value & 16) audio.play(SoundId::Detected, nullptr, 0.85f, 0.54f, 0.09f);
            }
            break;
        case EventKind::EnemyDied: break;
        case EventKind::WaveRiskActive: audio.play(SoundId::LevelUp, nullptr, 0.85f, 1.08f); break;
        case EventKind::Assist: audio.play(SoundId::Hitmarker, nullptr, 0.7f, 1.15f); break;
        case EventKind::Savior: audio.play(SoundId::Medal, nullptr, 0.9f, 1.1f); break;
        // Modular track event sounds (audio_equipment / audio_events / audio_coop_ping / etc.)
        case EventKind::MolotovBreak:
        case EventKind::C4Stick:
        case EventKind::C4Detonate:
        case EventKind::ClaymorePlace:
        case EventKind::ClaymoreTrigger:
        case EventKind::StimUse:
        case EventKind::FieldCratePlace:
        case EventKind::FieldCrateUse:
        case EventKind::RocketLaunch:
        case EventKind::CryoBurst:
        case EventKind::ThrowingKnifeThrow:
        case EventKind::ThrowingKnifeStick:
        case EventKind::SpecialWaveAnnounce:
        case EventKind::ContractStart:
        case EventKind::ContractComplete:
        case EventKind::ContractFailed:
        case EventKind::LootRare:
        case EventKind::KillstreakReady:
        case EventKind::UavActive:
        case EventKind::MortarIncoming:
        case EventKind::MortarImpact:
        case EventKind::OverdriveActive:
        case EventKind::Ping:
        case EventKind::PyroFlame:
            // Player M2 Flamethrower already plays SoundId::ShotFlamethrower via EventKind::Shot (no double sound).
            if (actsLike(static_cast<WeaponClass>(e.value), WeaponClass::Flamethrower)) break;
            [[fallthrough]];
        case EventKind::PyroTankExplosion:
        case EventKind::EnemyDmr:
        case EventKind::MedicStationPlaced:
        case EventKind::MedicStationHeal:
        case EventKind::MedicStationEnded:
        case EventKind::SpecialMagLoaded:
        case EventKind::SpecialMagShot:
        case EventKind::SpecialMagEmpty:
        case EventKind::AdrenalineStandUp:
        case EventKind::AdrenalineReady:
        case EventKind::PhantomTeleport:
        case EventKind::PhantomKatanaDraw:
        case EventKind::JammerPulseIncoming:
        case EventKind::JammerPulseHit:
        case EventKind::NapalmAiming:
        case EventKind::NapalmCall:
        case EventKind::NapalmImpact:
        case EventKind::NapalmBurn:
        case EventKind::PhantomKatanaSlash:
        case EventKind::PhantomShurikenThrow:
        case EventKind::SentryDeploy:
        case EventKind::SentryLock:
        case EventKind::SentryShot:
        case EventKind::PlayerSentryDeploy:
        case EventKind::PlayerSentryLock:
        case EventKind::PlayerSentryShot:
        case EventKind::PlayerSentryDestroyed:
        case EventKind::HunterDroneLaunch:
        case EventKind::HunterDroneLock:
        case EventKind::HunterDroneExplosion:
        case EventKind::DroneExplosion:
        case EventKind::EmpExplosion:
        case EventKind::VexAnnounce:
        case EventKind::SuitOn:
        case EventKind::SuitOff:
        case EventKind::SuitHit:
        case EventKind::MinigunSpinup:
        case EventKind::MinigunShot:
        case EventKind::MinigunSpindown:
        case EventKind::MinigunEmpty:
        case EventKind::VexLanding:
        case EventKind::VexPhaseChange:
        case EventKind::VexLaserWarn:
        case EventKind::VexFlare:
        case EventKind::VexRocketSalvo:
        case EventKind::VexBlackoutHack:
        case EventKind::VexShieldOverload:
        case EventKind::VexShieldBreak:
        case EventKind::VexModuleDestroyed:
        case EventKind::VexExoJump:
        case EventKind::VexBodyguardCall:
        case EventKind::VexDefeated:
        case EventKind::OverdriveVoteStart:
        case EventKind::OverdriveEngaged:
        case EventKind::EvacStart:
        case EventKind::EvacSuccess:
        case EventKind::ChaosMutatorAnnounce:
        case EventKind::MidWaveEventStart:
        case EventKind::MidWaveEventWarning:
        case EventKind::MidWaveEventEnd:
        case EventKind::WeaponRouletteSwap:
        case EventKind::ChainReactionBlast:
        case EventKind::UpgradeDraftStart:
        case EventKind::UpgradePicked:
        case EventKind::UpgradeLost:
        case EventKind::ChainLightningArc:
        case EventKind::UpgradeShockwave:
        case EventKind::FocusFireBlast:
        case EventKind::UpgradeProc:
        case EventKind::MysteryCrateSpawn:
        case EventKind::MysteryCrateOpen:
        case EventKind::MysteryCrateTick:
        case EventKind::MysteryCrateResult:
        case EventKind::PeaShooterShot:
        case EventKind::DuelStart:
        case EventKind::DuelLeadChange:
        case EventKind::DuelFinalTick:
        case EventKind::DuelEnd:
        case EventKind::DuelRoast:
        case EventKind::TacticalNukeDetonate:
        case EventKind::CrownLost:
        case EventKind::DictatorChosen:
        case EventKind::VexCannonShot:
        case EventKind::K9Bark:
        case EventKind::K9Bite:
        case EventKind::K9Whine:
        case EventKind::FortressCash:
        case EventKind::FortressShop:
        case EventKind::FortressSector:
        case EventKind::FortressOnline:
        case EventKind::FortressPad:
        case EventKind::FortressTurretFire: {
            const SoundEventContext ctx{
                audio,
                world,
                listenerPos,
                coopOwnSlot,
                [](const World& w, Vec3 l, Vec3 p) { return isSoundOccluded(w.blocks(), l, p); },
                [](void* user, float spread) { return static_cast<PitchJitter*>(user)->pitch(spread); },
                &jitter,
            };
            if (!playTrackEventEquipment(e, ctx) && !playTrackEventEvents(e, ctx) &&
                !playTrackEventCoopPing(e, ctx)) {
                (void)(playTrackEventFieldNew(e, ctx) || playTrackEventKsAirstrike(e, ctx) ||
                       playTrackEventKsTurret(e, ctx) || playTrackEventKsJuggernaut(e, ctx) ||
                       playTrackEventKsK9(e, ctx));
            }
            break;
        }
        }
    }
    if (!restartedInTick && !streakKillsInTick.empty()) {
        std::sort(streakKillsInTick.begin(), streakKillsInTick.end());
        streakKillsInTick.erase(std::unique(streakKillsInTick.begin(), streakKillsInTick.end()),
                                streakKillsInTick.end());
        const float baseLead = std::max(0.0f, streakMinDelay) + STREAK_LEAD_DELAY_SEC;
        if (streakKillsInTick.size() == 1) {
            const int kills = streakKillsInTick[0];
            bool hasPendingStreak = false;
            float lastRem = 0.0f;
            for (PendingStreakChime& p : g_streakRollup.pending) {
                if (p.isRecordChime) continue;
                hasPendingStreak = true;
                if (p.kills < kills) p.playLayer = false;
                lastRem = std::max(lastRem, p.remainingSec);
            }
            if (!hasPendingStreak) {
                // Single streak kill in tick: immediate pitched chime + matching tier stinger.
                playStreakSoundNow(audio, kills, 1.0f, baseLead, true);
            } else {
                // Extend an active rollup cleanly without double-firing lower tier stingers.
                g_streakRollup.pending.push_back(
                    PendingStreakChime{std::max(baseLead, lastRem + STREAK_ROLLUP_STEP_SEC), kills, 1.0f, true, false});
            }
        } else {
            // Multiple streak kills in the same tick (e.g. RPG/Napalm/Nuke): schedule up to 3 rapid
            // ascending rollup chimes spaced ~48 ms apart ending at the peak with its matching tier stinger.
            int first = streakKillsInTick.front();
            const int peak = streakKillsInTick.back();
            // Replace any unfired rollup chimes while preserving any pending record crystal chime.
            std::vector<PendingStreakChime> preservedRecords;
            for (const PendingStreakChime& p : g_streakRollup.pending) {
                if (p.isRecordChime) {
                    preservedRecords.push_back(p);
                } else {
                    first = std::min(first, p.kills);
                }
            }
            g_streakRollup.pending = std::move(preservedRecords);
            if (streakKillsInTick.size() == 2 && first == streakKillsInTick.front()) {
                g_streakRollup.pending.push_back(PendingStreakChime{baseLead, first, 0.86f, false, false});
                g_streakRollup.pending.push_back(
                    PendingStreakChime{baseLead + STREAK_ROLLUP_STEP_SEC, peak, 1.0f, true, false});
            } else {
                int mid = streakKillsInTick[streakKillsInTick.size() / 2];
                if (mid <= first) mid = first + (peak - first) / 2;
                if (mid <= first || mid >= peak) {
                    g_streakRollup.pending.push_back(PendingStreakChime{baseLead, first, 0.86f, false, false});
                    g_streakRollup.pending.push_back(
                        PendingStreakChime{baseLead + STREAK_ROLLUP_STEP_SEC, peak, 1.0f, true, false});
                } else {
                    g_streakRollup.pending.push_back(PendingStreakChime{baseLead, first, 0.82f, false, false});
                    g_streakRollup.pending.push_back(
                        PendingStreakChime{baseLead + STREAK_ROLLUP_STEP_SEC, mid, 0.91f, false, false});
                    g_streakRollup.pending.push_back(
                        PendingStreakChime{baseLead + 2.0f * STREAK_ROLLUP_STEP_SEC, peak, 1.0f, true, false});
                }
            }
        }
    }
    if (allPlatesBroken) {
        audio.play(SoundId::ArmorBreak, nullptr, 1.0f, jitter.pitch(0.025f));
    }
}

LowHealthAudio lowHealthAudio(const PlayerState& s) {
    LowHealthAudio w;
    if (s.dead) return w;
    const float ratio = s.health / std::max(s.healthMax, 1.0f);
    w.muffle = std::clamp((0.40f - ratio) / 0.30f, 0.0f, 1.0f); // starts muffling below 40%, max at 10%
    if (ratio < 0.35f) w.beatsPerMin = 70.0f + 50.0f * std::clamp((0.35f - ratio) / 0.25f, 0.0f, 1.0f);
    return w;
}

// Per-frame audio: mute in background, low-health muffle, room reverb, ambient, and music.
void updateAudioFrame(AppState& a, double frameTime) {
    Audio& audio = *a.audio;
    audio.setMuted(a.live && a.settings.muteInBackground && !IsWindowFocused());
    float target = 0.0f;
    // Keep live combat low-health muffle during in-game Fortress overlays (Shop, Pad Popup, Loadout Picker),
    // but clear it in true menus and the paused Sandbox panel.
    if (a.isGame && a.world->game() && !a.isMenuOverlayOpen() && !a.ui.sandboxMenuOpen &&
        a.world->state().game.waves.phase != WavePhase::End) {
        PlayerState healthyDummy;
        healthyDummy.health = 100.0f;
        const GameState& gs = a.world->state().game;
        const PlayerState& mufflePlayer =
            gs.player.bledOut ? (gs.spectator.active ? gs.spectator.player : healthyDummy)
                              : gs.player;
        target = lowHealthAudio(mufflePlayer).muffle;
    }
    a.muffleNow += (target - a.muffleNow) * std::min(1.0f, GetFrameTime() * 3.0f);
    audio.setMuffle(a.muffleNow);
    a.muffleMax = std::max(a.muffleMax, a.muffleNow);

    const float targetReverb =
        a.o.testReverb >= 0.0f
            ? a.o.testReverb
            : (a.ui.soundTestOpen && a.ui.soundTestReverb >= 0.0f
                   ? a.ui.soundTestReverb
                   : (a.wb.open ? 0.14f : roomReverbAmount(*a.scene, a.world->blocks(), a.frame.camera.eye)));
    if (a.o.testReverb >= 0.0f || (a.ui.soundTestOpen && a.ui.soundTestReverb >= 0.0f)) {
        a.currentReverb = targetReverb;
    } else {
        a.currentReverb += (targetReverb - a.currentReverb) * std::min(1.0f, GetFrameTime() * 4.0f);
    }
    audio.setReverb(a.currentReverb);
    // Ambient (never silence) & menu/workbench music (always off in combat).
    if (a.ui.soundTestOpen) {
        if (a.ui.soundTestAmbient == 1) audio.setAmbient(0.85f, 0.55f, 0.0f);
        else if (a.ui.soundTestAmbient == 2) audio.setAmbient(0.45f, 0.80f, 0.10f);
        else if (a.ui.soundTestAmbient == 3) audio.setAmbient(0.05f, 0.18f, 0.90f);
        else audio.setAmbient(0.0f, 0.0f, 0.0f);
        audio.setMusic(a.ui.soundTestMusic);
        audio.setOverdriveMusic(false, false);
        audio.setBossMusic(false, false);
    } else {
        // Play menu music only for true menus; keep active in-game/Boss/Overdrive music and full ambient
        // atmosphere running during Sandbox panel and live Fortress overlays (Shop, HQ, Pad Popup, Loadout Picker).
        const bool musicActive = a.isMenuOverlayOpen();
        audio.setMusic(musicActive);
        bool odMusicActive = false;
        bool odIntense = false;
        bool bossMusicActive = false;
        bool bossFinal = false;
        if (a.isGame && a.world->game() && a.settings.overdriveMusic && !musicActive) {
            const GameState& gs = a.world->state().game;
            if (gs.waves.phase != WavePhase::End && gs.waves.phase != WavePhase::Off) {
                // Boss music plays exclusively while Commander VEX is active (Phase 2 of Wave 10, 20, 30, ... or Sandbox VEX).
                if (gs.vex.active) {
                    bossMusicActive = true;
                    bossFinal = gs.vex.phase >= 2 || gs.vex.overheated;
                } else {
                    for (const SoldierState& soldier : gs.soldiers) {
                        if (soldier.alive && !soldier.dummy && !soldier.mini && isFinalBoss(soldier.type)) {
                            bossMusicActive = true;
                            break;
                        }
                    }
                }
                if (gs.overdrive.active || gs.overdrive.evacActive) {
                    odMusicActive = true;
                    odIntense = gs.overdrive.evacActive || gs.overdrive.midWaveEvent != MidWaveEvent::None;
                }
            }
        }
        // When Boss music is available and a live boss is active, crossfade cleanly from Overdrive to Boss.
        const bool playBoss = bossMusicActive && audio.status().bossMusicReady;
        audio.setBossMusic(playBoss, bossFinal);
        audio.setOverdriveMusic(odMusicActive && !playBoss, odIntense);
        float aWind = 0.0f, aInd = 0.0f, aHall = 0.0f;
        ambientZones(*a.scene, a.frame.camera.eye, &aWind, &aInd, &aHall);
        const float ambFactor = musicActive ? 0.22f : 1.0f;
        audio.setAmbient(aWind * ambFactor, aInd * ambFactor, aHall * ambFactor);
    }
    // Drain or reset scheduled same-tick multi-kill rollup chimes and record crystal accents per frame.
    if ((g_streakRollup.owner != nullptr && g_streakRollup.owner != &audio) || a.done || !a.audioOn || !a.isGame ||
        a.ui.inMainMenu || a.ui.resultsOpen || a.ui.soundTestOpen || a.sceneSwitch != 0) {
        g_streakRollup.reset(&audio);
        a.banner.streakRecordChimePending = false;
    } else {
        g_streakRollup.owner = &audio;
        if (a.banner.streakRecordChimePending) {
            a.banner.streakRecordChimePending = false;
            float peakRem = STREAK_LEAD_DELAY_SEC;
            for (const PendingStreakChime& p : g_streakRollup.pending) {
                if (!p.isRecordChime) peakRem = std::max(peakRem, p.remainingSec);
            }
            g_streakRollup.pending.push_back(
                PendingStreakChime{peakRem + STREAK_RECORD_CHIME_TAIL_SEC, 0, 0.85f, false, true});
        }
        if (!g_streakRollup.pending.empty() && !a.isPaused()) {
            const float dt = std::clamp(static_cast<float>(frameTime), 0.0f, 0.1f);
            std::size_t writeIdx = 0;
            for (std::size_t i = 0; i < g_streakRollup.pending.size(); ++i) {
                PendingStreakChime chime = g_streakRollup.pending[i];
                if (chime.remainingSec <= dt) {
                    const float delay = std::max(0.0f, chime.remainingSec);
                    if (chime.isRecordChime) {
                        audio.play(SoundId::Medal, nullptr, chime.volume, STREAK_RECORD_CHIME_PITCH, delay);
                    } else {
                        playStreakSoundNow(audio, chime.kills, chime.volume, delay, chime.playLayer);
                    }
                } else {
                    chime.remainingSec -= dt;
                    g_streakRollup.pending[writeIdx++] = chime;
                }
            }
            g_streakRollup.pending.resize(writeIdx);
        }
    }
    audio.update(static_cast<float>(frameTime));
}

} // namespace milly::main_internal
