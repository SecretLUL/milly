#include "client/coop_client.h"

#include "client/update_start.h"
#include "core/game.h"
#include "core/tick.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

inline constexpr double INTERP_VERZOEGERUNG = 0.055; // 55 ms (~1,65 Snapshots bei 30 Hz)

float mischeWinkelKurz(float a, float b, float t) {
    float diff = std::fmod(b - a + PI, 2.0f * PI);
    if (diff < 0.0f) diff += 2.0f * PI;
    diff -= PI;
    return a + diff * t;
}

float mischeAnteilVorwaerts(float a, float b, float t) {
    if (a <= 0.0f && b <= 0.0f) return 0.0f;
    if (b >= a) return a + (b - a) * t;
    if (a > 0.5f && b <= 0.001f) {
        const float v = a + (1.0f - a) * t;
        return v >= 0.995f ? 0.0f : v;
    }
    return b;
}

// Events that the client already triggers locally at 0 ms during own prediction
// (so do not play twice from the server for own player slot).
bool isLocallyPredictedEvent(EventKind kind) {
    switch (kind) {
    case EventKind::Shot:
    case EventKind::ShotSuppressed:
    case EventKind::ShotgunShot:
    case EventKind::GrenadeLaunch:
    case EventKind::DryFire:
    case EventKind::ReloadStart:
    case EventKind::ReloadEnd:
    case EventKind::Chamber:
    case EventKind::Pump:
    case EventKind::ShellInsert:
    case EventKind::WeaponDraw:
    case EventKind::FireModeSwitch:
    case EventKind::UnderbarrelSwitch:
    case EventKind::BipodDeploy:
    case EventKind::Footstep:
    case EventKind::FootstepMetal:
    case EventKind::Jump:
    case EventKind::Land:
    case EventKind::SlideStart:
    case EventKind::Mantle:
    case EventKind::HoldBreath:
    case EventKind::ReleaseBreath:
    // Wave 2 juggernaut: minigun locally predicted (0 ms)
    case EventKind::MinigunSpinup:
    case EventKind::MinigunShot:
    case EventKind::MinigunSpindown:
    case EventKind::MinigunEmpty:
    // Special magazine completion locally predicted (prevents duplicate sound on co-op client)
    case EventKind::SpecialMagLoaded:
    // v3.0 Overdrive temp weapons locally predicted (0 ms)
    case EventKind::VexCannonShot:
    case EventKind::PeaShooterShot:
        return true;
    default:
        return false;
    }
}

} // namespace

bool CoopClient::connect(const std::string& address, std::uint16_t port, const std::string& name, const Loadout& loadout,
                          const std::string& ticket, bool wantPvp1v1, bool wantFortress) {
    disconnect();
    address_ = address;
    port_ = port;
    name_ = name.empty() ? "Player" : name;
    loadoutText_ = toTextEquipped(loadout); // only equipped weapons: stays short enough for packets
    ticket_ = ticket;
    wantPvp1v1_ = wantPvp1v1;
    wantFortress_ = wantPvp1v1 ? false : wantFortress;
    error_.clear();
    statusText_ = "Connecting to " + address + ":" + std::to_string(port) + " ...";
    std::string f;
    if (!net_.connect(address, port, &f)) {
        error_ = f;
        statusText_.clear();
        phase_ = Phase::Off;
        return false;
    }
    phase_ = Phase::Connecting;
    return true;
}

void CoopClient::disconnect() {
    net_.disconnect();
    phase_ = Phase::Off;
    ownSlot_ = -1;
    allUnlocked_ = false;
    isSolo_ = false;
    isPvp1v1_ = false;
    wantPvp1v1_ = false;
    fortress_ = false;
    wantFortress_ = false;
    mirrorRandom_ = false;
    pvpLookSnapPending_ = false;
    lastAppliedPvpMirrorRound_ = -1;
    withAccount_ = false;
    isRoomPrivate_ = false;
    roomCode_.clear();
    ticket_.clear();
    ready_ = false;
    hardcore_ = false;
    hasSnapshot_ = false;
    newSnapshotArrived_ = false;
    renderServerTick_ = 0;
    renderServerTickFrac_ = 0;
    hasServerClock_ = false;
    serverClockOffset_ = 0.0;
    lastWeaponActionSeq_ = 0;
    lastShotSeq_ = 0;
    lastShotLeftSeq_ = 0;
    wasReloading_ = false;
    spectatorSlot_ = -1;
    snapBuffer_.clear();
    inputHistory_.clear();
    for (auto& vp : prediction_) vp = PredictionPoint{};
    pendingNetEvents_.clear();
    pendingNetProgress_.clear();
    progressSyncQueue_.clear();
    teammateChangeQueue_.clear();
    lobby_ = PacketLobbyState{};
    lastFieldKs_ = PacketFieldKsWorld{};
    lastOverdrive_ = PacketOverdriveWorld{};
    lastBaseWorld_ = PacketBaseWorld{};
    lastEnemyBatch_ = PacketEnemyBatch{};
    statusText_.clear();
}

void CoopClient::sendLoadout(const Loadout& loadout) {
    loadoutText_ = toTextEquipped(loadout); // only equipped weapons: stays short enough for packets
    if (phase_ == Phase::Lobby || phase_ == Phase::InGame) {
        net_.send(packLoadoutUpdate(loadoutText_), true);
    }
}

void CoopClient::setAppearance(const NetAppearance& appearance) {
    if (appearance == appearance_) return;
    appearance_ = appearance;
    if (phase_ == Phase::Lobby || phase_ == Phase::InGame) {
        net_.send(packAppearanceUpdate(appearance_), true);
    }
}

void CoopClient::setReady(bool ready) {
    ready_ = ready;
    if (phase_ == Phase::Lobby) {
        PacketLobbyAction a;
        a.ready = ready_;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::sendHardcore(bool hardcore) {
    if (phase_ == Phase::Lobby) {
        PacketLobbyAction a;
        a.ready = ready_;
        a.setHardcore = true;
        a.hardcore = hardcore;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::sendFortress(bool fortress) {
    if (phase_ == Phase::Lobby && !isPvp1v1_) {
        PacketLobbyAction a;
        a.ready = ready_;
        a.setFortress = true;
        a.fortress = fortress;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::sendMirrorRandom(bool mirrorRandom) {
    if (phase_ == Phase::Lobby && isPvp1v1_) {
        PacketLobbyAction a;
        a.ready = ready_;
        a.setMirrorRandom = true;
        a.mirrorRandom = mirrorRandom;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::voteRematch() {
    if (phase_ == Phase::InGame && isPvp1v1_) {
        PacketLobbyAction a;
        a.rematchVote = true;
        net_.send(packLobbyAction(a), true);
    }
}

bool CoopClient::consumePvpLookSnap(float& yawOut, float& pitchOut) {
    if (!pvpLookSnapPending_) return false;
    pvpLookSnapPending_ = false;
    yawOut = pvpLookSnapYaw_;
    pitchOut = pvpLookSnapPitch_;
    return true;
}

void CoopClient::startRound() {
    if (phase_ == Phase::Lobby) {
        PacketLobbyAction a;
        a.ready = true;
        a.start = true;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::returnToLobby() {
    if (phase_ == Phase::InGame) {
        PacketLobbyAction a;
        a.backToLobby = true;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::setSoloPause(bool paused) {
    if (phase_ == Phase::InGame && isSolo_) {
        PacketLobbyAction a;
        a.setPaused = true;
        a.paused = paused;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::endRoundOnServer() {
    if (phase_ == Phase::InGame && isSolo_) {
        PacketLobbyAction a;
        a.endRound = true;
        net_.send(packLobbyAction(a), true);
    }
}

void CoopClient::restartSolo() {
    if (phase_ == Phase::InGame && isSolo_) {
        PacketLobbyAction a;
        a.start = true;
        net_.send(packLobbyAction(a), true);
    }
}

bool CoopClient::consumeRoundStarted() {
    const bool r = sigRoundStarted_;
    sigRoundStarted_ = false;
    return r;
}

bool CoopClient::consumeReturnedToLobby() {
    const bool r = sigReturnedToLobby_;
    sigReturnedToLobby_ = false;
    return r;
}

bool CoopClient::consumeConnectionLost() {
    const bool r = sigDisconnected_;
    sigDisconnected_ = false;
    return r;
}

bool CoopClient::consumeProgressSync(PacketProgressSync& out) {
    if (progressSyncQueue_.empty()) return false;
    out = std::move(progressSyncQueue_.front());
    progressSyncQueue_.pop_front();
    return true;
}

bool CoopClient::consumeTeammateChange(TeammateChange& out) {
    if (teammateChangeQueue_.empty()) return false;
    out = std::move(teammateChangeQueue_.front());
    teammateChangeQueue_.pop_front();
    return true;
}

bool CoopClient::applyFirstSnapshotImmediately(World& world) {
    if (phase_ != Phase::InGame || !world.game() || !newSnapshotArrived_) return false;
    applySnapshot(world, lastSnap_);
    newSnapshotArrived_ = false;
    world.refreshState();
    return true;
}

void CoopClient::applySnapshot(World& world, const PacketSnapshot& snap) {
    Game* game = world.game();
    if (!game) return;
    GameState& s = game->mutableState();

    const bool rentalChanged = (s.player.hasRentalWeapon != snap.player.hasRentalWeapon) ||
                               (s.player.rentalWeaponSlot != snap.player.rentalWeaponSlot) ||
                               (s.player.rentalWeaponSeed != snap.player.rentalWeaponSeed);
    const bool downedChanged = (s.player.downed != snap.player.downed) || rentalChanged;
    const bool pvpRoundChanged =
        snap.pvp.active && (!hasSnapshot_ || s.pvp.round != snap.pvp.round ||
                            (s.pvp.phase != PvpPhase::Freeze && snap.pvp.phase == PvpPhase::Freeze));
    const bool respawned =
        !hasSnapshot_ || pvpRoundChanged || (s.player.bledOut && !snap.player.bledOut) ||
        (s.player.downed && !snap.player.downed) || (s.player.dead && !snap.player.dead);
    hasSnapshot_ = true;

    // 1. Own position: verify client-side prediction against server position.
    Vec3 rememberedPos = s.player.pos;
    bool seqFound = false;
    if (snap.ackedSeq > 0) {
        const PredictionPoint& vp = prediction_[snap.ackedSeq % prediction_.size()];
        if (vp.seq == snap.ackedSeq) {
            rememberedPos = vp.pos;
            seqFound = true;
        }
    }
    const Vec3 errorPos = snap.player.pos - (seqFound ? rememberedPos : s.player.pos);
    const float dist = length(errorPos);
    if (respawned || snap.player.bledOut || dist > 1.8f) {
        // Large jump / respawn / first snapshot / 1v1 side swap: set directly and clear history.
        s.player.pos = snap.player.pos;
        s.player.vel = snap.player.vel;
        s.player.moving = snap.player.moving;
        game->physics().teleportCharacter(snap.player.pos);
        for (auto& vp : prediction_) vp = PredictionPoint{};
        if (pvpRoundChanged) {
            const float targetYaw =
                (snap.pvp.phase == PvpPhase::Freeze && ownSlot_ >= 0 && ownSlot_ < 2)
                    ? game->pvpSpawnYaw(ownSlot_, snap.pvp.sidesSwapped)
                    : snap.player.yaw;
            const float targetPitch = (snap.pvp.phase == PvpPhase::Freeze) ? 0.0f : snap.player.pitch;
            s.player.yaw = targetYaw;
            s.player.pitch = targetPitch;
            pvpLookSnapYaw_ = targetYaw;
            pvpLookSnapPitch_ = targetPitch;
            pvpLookSnapPending_ = true;
        }
    } else if (dist > 0.08f) {
        // Smooth correction toward server + shift entire stored prediction history,
        // so the same error is never corrected twice (no rubberbanding!).
        const Vec3 corr = errorPos * 0.25f;
        s.player.pos = s.player.pos + corr;
        game->physics().teleportCharacter(s.player.pos);
        for (auto& vp : prediction_) {
            if (vp.seq >= snap.ackedSeq && vp.seq > 0) vp.pos = vp.pos + corr;
        }
    }

    // 2. Authoritative player values (health, armor, grenades, co-op status).
    s.player.health = snap.player.health;
    s.player.healthMax = snap.player.healthMax;
    s.player.armor = snap.player.armor;
    s.player.armorMax = snap.player.armorMax;
    s.player.sparePlates = snap.player.sparePlates;
    s.player.plateRatio = snap.player.plateRatio;
    s.player.fragGrenades = snap.player.fragGrenades;
    s.player.tacticalGrenades = snap.player.tacticalGrenades;
    s.player.tacticalKind = snap.player.tacticalKind;
    s.player.grenadeInHand = snap.player.grenadeInHand;
    s.player.grenadeCook = snap.player.grenadeCook;
    s.player.throwRatio = snap.player.throwRatio;
    s.player.knifeRatio = snap.player.knifeRatio;
    s.player.dead = snap.player.dead;
    s.player.downed = snap.player.downed;
    s.player.bleedoutRemaining = snap.player.bleedoutRemaining;
    s.player.bledOut = snap.player.bledOut;
    s.player.reviveProgress = snap.player.reviveProgress;
    s.player.revivingRatio = snap.player.revivingRatio;
    s.player.revivingTarget = snap.player.revivingTarget;
    s.player.canRevive = snap.player.canRevive;
    s.player.reviveShieldRemaining = snap.player.reviveShieldRemaining;
    // v9: Equipment, field, buffs & killstreaks
    s.player.lethalKind = snap.player.lethalKind;
    s.player.fieldKind = snap.player.fieldKind;
    s.player.fieldCharge = snap.player.fieldCharge;
    s.player.stimRemaining = snap.player.stimRemaining;
    s.player.stimRatio = snap.player.stimRatio;
    s.player.hasC4Active = snap.player.hasC4Active;
    s.player.canInteract = snap.player.canInteract;
    s.player.interactKind = snap.player.interactKind;
    s.player.killstreak = snap.player.killstreak;
    s.player.streakReadyMask = snap.player.streakReadyMask;
    s.player.buffMask = snap.player.buffMask;
    s.player.buffDamageRemaining = snap.player.buffDamageRemaining;
    s.player.buffSpeedRemaining = snap.player.buffSpeedRemaining;
    s.player.overdriveRemaining = snap.player.overdriveRemaining;
    s.player.hasRentalWeapon = snap.player.hasRentalWeapon;
    s.player.rentalWeaponSlot = snap.player.rentalWeaponSlot;
    s.player.rentalWeaponSeed = snap.player.rentalWeaponSeed;
    s.player.knifeStabKind = snap.player.knifeStabKind;
    // Boss offensive Phase 1: Phantom stun, EMP disruption & Sentry aggro priority target
    s.player.stunRemaining = snap.player.stunRemaining;
    s.player.empRemaining = snap.player.empRemaining;
    s.player.sentryLockActive = snap.player.sentryLockActive;
    // Phase 2 BIG BOSS: VEX 2-wave buff
    s.player.vexBuffKind = snap.player.vexBuffKind;
    s.player.vexBuffWaves = snap.player.vexBuffWaves;
    // v14: feature group blocks (Napalm aiming is locally predicted, see below)
    s.player.fieldExtra = snap.player.fieldExtra;
    s.player.ksTurret = snap.player.ksTurret;
    s.player.ksJuggernaut = snap.player.ksJuggernaut;

    // 3. Gently reconcile ammo, reserve & active weapon (e.g. after picking up loot, wave pause,
    //    downed pistol, or if client & server diverged on weapon swap/reload).
    // Important: track weapon actions (reload, swap, knife) and normal shooting separately, so
    // ghost shots after a cancelled reload never delay server correction indefinitely!
    const bool weaponActionAcked =
        lastWeaponActionSeq_ == 0 ||
        static_cast<std::int32_t>(snap.ackedSeq - lastWeaponActionSeq_) >= 0;
    const bool shotRightAcked =
        lastShotSeq_ == 0 ||
        static_cast<std::int32_t>(snap.ackedSeq - lastShotSeq_) >= 0;
    const bool shotLeftAcked =
        lastShotLeftSeq_ == 0 ||
        static_cast<std::int32_t>(snap.ackedSeq - lastShotLeftSeq_) >= 0;
    const bool shotAcked = shotRightAcked && shotLeftAcked;
    const bool phaseChanged =
        (s.waves.phase != snap.waves.phase) || (s.pvp.phase != snap.pvp.phase) || pvpRoundChanged || respawned ||
        downedChanged;
    if (phaseChanged || weaponActionAcked) {
        s.player.knifeEquipped = snap.player.knifeEquipped;
        s.player.mortarAiming = snap.player.mortarAiming;
        s.player.mortarRoofBlocked = snap.player.mortarRoofBlocked;
        s.player.ksAirstrike = snap.player.ksAirstrike; // v14: Napalm designator (like mortar)
    }
    if (phaseChanged || (weaponActionAcked && shotAcked)) {
        if (phaseChanged) {
            game->syncClientRecoil(snap.player.recoilYaw, snap.player.recoilPitch, true);
        } else {
            const float dy = snap.player.recoilYaw - s.player.recoilYaw;
            const float dp = snap.player.recoilPitch - s.player.recoilPitch;
            if (std::fabs(dy) > 0.04f || std::fabs(dp) > 0.04f) {
                game->syncClientRecoil(snap.player.recoilYaw, snap.player.recoilPitch, false);
            } else if (std::fabs(dy) > 1.0e-4f || std::fabs(dp) > 1.0e-4f) {
                game->syncClientRecoil(s.player.recoilYaw + dy * 0.35f, s.player.recoilPitch + dp * 0.35f, false);
            }
        }
    }
    // 1v1 PvP Mirror Random: deterministically rebuild client's mirror loadout on round change
    // so attachments, mag sizes, fire modes, recoil & perks match the server identically.
    if (snap.pvp.active && snap.pvp.mirrorRandom &&
        (pvpRoundChanged || lastAppliedPvpMirrorRound_ != static_cast<int>(snap.pvp.round))) {
        game->applyClientPvpMirrorLoadout(static_cast<int>(snap.pvp.round));
        lastAppliedPvpMirrorRound_ = static_cast<int>(snap.pvp.round);
    }
    // v18: apply Overdrive world + own player state BEFORE syncClientWeapon() so ForbiddenRpg,
    // PeaShooter, and WeaponRoulette seed/slot are reconstructed with exact server values.
    const OverdriveTempWeapon prevTempWeapon = s.player.overdrive.tempWeapon;
    const std::uint32_t prevRouletteSeed = s.player.overdrive.rouletteSeed;
    const std::uint8_t prevRouletteSlot = s.player.overdrive.rouletteSlot;
    if (snap.hasOverdrive) {
        s.overdrive = lastOverdrive_.world;
        s.player.overdrive = lastOverdrive_.player;
        s.hud.duelWins = s.player.overdrive.roundDuelWins;
        s.hud.mysteryCrates = s.player.overdrive.roundMysteryCrates;
        s.hud.maxCrownStacks = s.player.overdrive.roundMaxCrownStacks;
    } else {
        s.overdrive = OverdriveWorldState{};
        s.player.overdrive = OverdrivePlayerState{};
        lastOverdrive_ = PacketOverdriveWorld{};
    }
    const bool overdriveWeaponChanged =
        (prevTempWeapon != s.player.overdrive.tempWeapon) ||
        (prevRouletteSeed != s.player.overdrive.rouletteSeed) ||
        (prevRouletteSlot != s.player.overdrive.rouletteSlot);

    // v27: apply Fortress player state BEFORE syncClientWeapon() so Overclock mag/reload changes take effect immediately.
    const auto prevOverclock = s.player.fortress.overclock;
    s.player.fortress = snap.player.fortress;
    const bool overclockChanged = (prevOverclock != s.player.fortress.overclock);

    const int targetSlots = std::clamp(snap.weaponCount, 2, STATE_WEAPON_SLOTS);
    bool weaponMismatch = (s.activeWeapon != snap.activeWeapon) ||
                          (s.weapon.weaponClass != snap.weapon.weaponClass) ||
                          (s.weapon.akimbo != snap.weapon.akimbo) ||
                          (s.weaponCount != targetSlots) ||
                          rentalChanged ||
                          overdriveWeaponChanged ||
                          overclockChanged ||
                          (s.weapon.magazine != snap.weapon.magazine) ||
                          (s.weapon.underbarrelKind != snap.weapon.underbarrelKind) ||
                          (s.weapon.fireMode != snap.weapon.fireMode);
    if (!weaponMismatch) {
        for (int i = 0; i < targetSlots; ++i) {
            if (i == s.activeWeapon) continue;
            const WeaponState& local = s.weaponSlots[static_cast<std::size_t>(i)];
            const WeaponState& srv = snap.weaponSlots[static_cast<std::size_t>(i)];
            if (local.weaponClass != srv.weaponClass || local.akimbo != srv.akimbo ||
                local.magazine != srv.magazine || local.underbarrelKind != srv.underbarrelKind ||
                local.fireMode != srv.fireMode) {
                weaponMismatch = true;
                break;
            }
        }
    }
    if (weaponMismatch && (phaseChanged || weaponActionAcked)) {
        game->syncClientWeapon(snap.activeWeapon, snap.weapon, snap.weaponSlots, snap.weaponCount,
                               snap.player.rentalWeaponSlot, snap.player.rentalWeaponSeed);
    }
    if (s.activeWeapon == snap.activeWeapon && s.weapon.weaponClass == snap.weapon.weaponClass) {
        s.weapon.reserve = snap.weapon.reserve;
        s.weapon.reserveMax = snap.weapon.reserveMax;
        s.weapon.underbarrelReserve = snap.weapon.underbarrelReserve;
        s.weapon.underbarrelReserveMax = snap.weapon.underbarrelReserveMax;
        s.weapon.underbarrelAmmo = snap.weapon.underbarrelAmmo;
        // Heal reload desync immediately (state mismatch or >25% progress drift, e.g. dual-mag jitter).
        const bool reloadStateMismatch = s.weapon.reloading != snap.weapon.reloading;
        const bool reloadDrift = s.weapon.reloading && snap.weapon.reloading &&
                                 std::fabs(s.weapon.reloadRatio - snap.weapon.reloadRatio) > 0.25f;
        if (phaseChanged || (weaponActionAcked && (reloadStateMismatch || reloadDrift))) {
            game->syncClientReload(snap.weapon.reloading, snap.weapon.reloadRatio, snap.weapon.ammo,
                                   snap.weapon.akimbo ? snap.weapon.ammoLeft : 0);
            if (s.weapon.akimbo && snap.weapon.akimbo && snap.weapon.reloading && snap.weapon.akimboReloadMask != 0) {
                s.weapon.akimboReloadMask = snap.weapon.akimboReloadMask;
            }
            if (snap.weapon.reloading && reloadStateMismatch) {
                game->syncClientRecoil(snap.player.recoilYaw, snap.player.recoilPitch, false);
            }
        }
        // Reconcile ammo per hand; if client has more ammo than server (ghost magazine), also correct during sustained fire.
        if (phaseChanged ||
            (weaponActionAcked && !s.weapon.reloading && !snap.weapon.reloading &&
             (shotRightAcked || s.weapon.ammo > snap.weapon.ammo))) {
            s.weapon.ammo = snap.weapon.ammo;
        }
        if (s.weapon.akimbo && snap.weapon.akimbo) {
            if (phaseChanged ||
                (weaponActionAcked && !s.weapon.reloading && !snap.weapon.reloading &&
                 (shotLeftAcked || s.weapon.ammoLeft > snap.weapon.ammoLeft))) {
                s.weapon.ammoLeft = snap.weapon.ammoLeft;
            }
            if (phaseChanged) {
                s.weapon.muzzleFlashLeft = snap.weapon.muzzleFlashLeft;
                s.weapon.shotNumberLeft = snap.weapon.shotNumberLeft;
                if (snap.weapon.reloading && snap.weapon.akimboReloadMask != 0) {
                    s.weapon.akimboReloadMask = snap.weapon.akimboReloadMask;
                }
            }
        } else if (!s.weapon.akimbo) {
            s.weapon.ammoLeft = 0;
            s.weapon.muzzleFlashLeft = 0.0f;
            s.weapon.shotNumberLeft = 0;
            s.weapon.akimboReloadMask = 0;
        }
    }
    if (s.stowedWeapon.weaponClass == snap.stowedWeapon.weaponClass) {
        s.stowedWeapon.akimbo = snap.stowedWeapon.akimbo;
        s.stowedWeapon.ammo = snap.stowedWeapon.ammo;
        s.stowedWeapon.ammoLeft = snap.stowedWeapon.akimbo ? snap.stowedWeapon.ammoLeft : 0;
        s.stowedWeapon.reserve = snap.stowedWeapon.reserve;
        s.stowedWeapon.reserveMax = snap.stowedWeapon.reserveMax;
    }
    s.weaponCount = targetSlots;
    for (int i = 0; i < s.weaponCount; ++i) {
        WeaponState& local = s.weaponSlots[static_cast<std::size_t>(i)];
        const WeaponState& srv = snap.weaponSlots[static_cast<std::size_t>(i)];
        if (i == s.activeWeapon) {
            local = s.weapon;
        } else if (local.weaponClass == srv.weaponClass) {
            local.akimbo = srv.akimbo;
            local.ammo = srv.ammo;
            local.ammoLeft = srv.akimbo ? srv.ammoLeft : 0;
            local.reserve = srv.reserve;
            local.reserveMax = srv.reserveMax;
            local.underbarrelAmmo = srv.underbarrelAmmo;
            local.underbarrelReserve = srv.underbarrelReserve;
            local.underbarrelReserveMax = srv.underbarrelReserveMax;
        } else if (phaseChanged || weaponActionAcked) {
            local = srv;
        }
    }

    // 4. Waves & stats.
    s.waves = snap.waves;
    s.hud.kills = snap.kills;
    s.hud.headshots = snap.headshots;
    s.hud.xpTotal = snap.xpTotal;
    s.hud.streak = snap.streak;
    s.hud.bestStreak = snap.bestStreak;
    s.hud.medals = snap.medals;
    s.hud.longestHit = snap.longestHit;
    s.hud.damageSum = static_cast<float>(snap.damage);
    s.hud.revives = snap.revives;
    s.hud.assists = snap.assists;
    s.hud.saviorKills = snap.saviorKills;
    s.hud.explosionKills = snap.explosionKills;
    s.hud.specialistKills = snap.specialistKills;
    s.hud.damageTaken = static_cast<float>(snap.damageTaken);
    s.hud.weapons = snap.weaponCounters;
    s.hud.flashblind = std::max(s.hud.flashblind, snap.flashbang);
    s.hud.tinnitus = std::max(s.hud.tinnitus, snap.earRinging);

    // 5. Teammates.
    s.teammates = snap.teammates;

    // 6. Living enemies (fixed indices, so interpolation in interpolate() works cleanly).
    std::size_t maxIdx = s.soldiers.size();
    for (const auto& ge : snap.enemies) maxIdx = std::max<std::size_t>(maxIdx, static_cast<std::size_t>(ge.index) + 1);
    if (s.soldiers.size() < maxIdx) s.soldiers.resize(maxIdx);
    for (SoldierState& g : s.soldiers) {
        g.alive = false;
        g.corpse = false;
    }
    for (const auto& ge : snap.enemies) {
        s.soldiers[ge.index] = ge.state;
        s.soldiers[ge.index].alive = true;
    }

    // 7. World objects (grenades, smoke, barrels, loot, helmets).
    s.grenades = snap.grenades;
    s.smoke = snap.smoke;
    for (std::size_t i = 0; i < s.barrels.size() && i < 32; ++i) {
        s.barrels[i].standing = (snap.barrelsStandingMask & (1u << i)) != 0;
    }
    s.loot = snap.loot;
    s.helmets = snap.helmets;
    s.fireZones = snap.firePatches;
    s.worldObjects = snap.worldObjects;
    s.pings = snap.pings;
    for (WorldPing& pi : s.pings) {
        if (pi.kind == PingKind::Enemy && pi.targetIndex >= 0 &&
            pi.targetIndex < static_cast<int>(s.soldiers.size()) &&
            s.soldiers[static_cast<std::size_t>(pi.targetIndex)].alive) {
            pi.detail = static_cast<std::uint8_t>(s.soldiers[static_cast<std::size_t>(pi.targetIndex)].type);
        } else if (pi.kind == PingKind::Sentry) {
            pi.detail = static_cast<std::uint8_t>(EnemyType::Technician);
        } else if (pi.kind == PingKind::Crate && pi.targetIndex >= 0 && pi.targetIndex <= 255) {
            pi.detail = static_cast<std::uint8_t>(pi.targetIndex);
        } else if (pi.kind == PingKind::LootDrop && pi.targetIndex >= 0) {
            pi.detail = static_cast<std::uint8_t>(pi.targetIndex & 0x0F);
        } else if (pi.kind == PingKind::FortressGate && pi.targetIndex >= 0 && pi.targetIndex < FORTRESS_SECTOR_COUNT) {
            pi.detail = static_cast<std::uint8_t>(pi.targetIndex);
        } else if (pi.kind == PingKind::FortressPad && pi.targetIndex >= 0 && pi.targetIndex < FORTRESS_PAD_COUNT) {
            pi.detail = static_cast<std::uint8_t>(s.fortress.pads[static_cast<std::size_t>(pi.targetIndex)].kind);
        }
    }
    s.mortarTargets = snap.mortarTargets;
    s.sentries = snap.sentries;
    s.vex = snap.vex;
    s.pvp = snap.pvp;
    s.spectator = snap.spectator;
    // v14: world block arrives in its own packet; snapshot indicates whether it is currently active.
    if (snap.hasFieldKs) {
        s.fieldKs = lastFieldKs_.world;
    } else {
        s.fieldKs = FieldKsWorld{};
        lastFieldKs_ = PacketFieldKsWorld{}; // also reset tick: after "Again", counting starts fresh
    }
    // v27: Operation Fortress world block (sectors, pads, break readiness) arrives in PacketBaseWorld.
    if (snap.hasBaseWorld) {
        s.fortress = lastBaseWorld_.world;
    } else {
        s.fortress = FortressWorldState{};
        lastBaseWorld_ = PacketBaseWorld{};
    }
    // v18: mirror synced Overdrive teammate counters onto s.teammates (world/player were applied before syncClientWeapon).
    if (snap.hasOverdrive) {
        for (TeammateState& tm : s.teammates) {
            for (const OverdriveTeammateVisual& tv : s.overdrive.teammateVisuals) {
                if (static_cast<int>(tv.slot) == tm.slot) {
                    tm.duelWins = tv.roundDuelWins;
                    tm.mysteryCrates = tv.roundMysteryCrates;
                    tm.maxCrownStacks = tv.roundMaxCrownStacks;
                    break;
                }
            }
        }
    }
}

void CoopClient::applyEvents(World& world, const PacketEvents& ep) {
    Game* game = world.game();
    if (!game) return;
    GameState& s = game->mutableState();

    for (const Event& ev : ep.events) {
        if (ev.kind == EventKind::EnemyDied) {
            // Spawn local ragdoll on client!
            const EnemyType type = static_cast<EnemyType>(ev.value & 0xF);
            const int part = (ev.value >> 4) & 0xFF;
            const bool helmet = (ev.value & (1 << 12)) != 0;
            const bool mini = (ev.value & (1 << 13)) != 0;
            game->spawnClientCorpse(type, helmet, ev.pos, ev.strength, ev.delay, part, ev.direction, mini);
            continue;
        }
        // Do not play own locally predicted sounds twice.
        if (ev.player == ownSlot_ && isLocallyPredictedEvent(ev.kind)) continue;
        pendingNetEvents_.push_back(ev);
    }

    for (const Tracer& sp : ep.tracers) s.tracers.push_back(sp);
    for (const KillFeedEntry& km : ep.killFeed) {
        s.hud.killFeed.push_back(km);
        if (s.hud.killFeed.size() > 5) s.hud.killFeed.erase(s.hud.killFeed.begin());
    }
    for (const XpPopup& xm : ep.xp) s.hud.xp.push_back(xm);
    for (const AwardPopup& a : ep.awards) {
        s.hud.awards.push_back(a);
        if (s.hud.awards.size() > 24) s.hud.awards.erase(s.hud.awards.begin());
    }
    for (const DamageIndicator& sr : ep.damage) s.hud.damage.push_back(sr);
    for (const DamageIndicator& en : ep.detected) s.hud.detected.push_back(en);
    if (ep.hitMarker) {
        s.hud.hitmarker = 1.0f;
        s.hud.hitmarkerKill = ep.hitKill;
        s.hud.hitmarkerHead = ep.hitHead;
        s.hud.hitmarkerArmor = ep.hitArmor;
    }
    if (ep.damageFlash > 0.0f) {
        s.hud.damageFlash = std::max(s.hud.damageFlash, ep.damageFlash);
    }
    for (const ProgressEvent& fe : ep.progress) pendingNetProgress_.push_back(fe);
}

void CoopClient::updateNetwork(World* world, double timeSec) {
    if (phase_ == Phase::Off) return;
    std::vector<NetClient::Message> msgs;
    net_.poll(msgs);

    for (const auto& msg : msgs) {
        if (msg.kind == NetClient::Message::Kind::Connected) {
            statusText_ = "Verbunden, melde an ...";
            PacketHello h;
            h.version = NET_PROTOCOL_VERSION;
            h.name = name_;
            h.loadoutText = loadoutText_;
            h.ticket = ticket_;
            h.hasAppearance = true;
            h.appearance = appearance_;
            h.wantPvp1v1 = wantPvp1v1_;
            h.wantFortress = wantFortress_;
            net_.send(packHello(h), true);
        } else if (msg.kind == NetClient::Message::Kind::Disconnected) {
            const bool warVerbunden = phase_ == Phase::Lobby || phase_ == Phase::InGame;
            error_ = warVerbunden ? "Verbindung zum Server verloren."
                                   : ("Server nicht erreichbar (" + address_ + ":" + std::to_string(port_) + ").");
            phase_ = Phase::Off;
            sigDisconnected_ = true;
            return;
        } else if (msg.kind == NetClient::Message::Kind::Packet) {
            if (msg.packetKind == PacketKind::Welcome) {
                PacketWelcome w;
                if (!unpackWelcome(msg.data.data(), msg.data.size(), w)) continue;
                if (!w.accepted) {
                    error_ = w.reason.empty() ? "Connection rejected by server." : w.reason;
                    if (error_.find("Spielversion") != std::string::npos ||
                        error_.find("Protokoll") != std::string::npos) {
                        notifyUpdateRequired(true);
                        if (error_.find("Milly.exe") == std::string::npos && error_.find("new") == std::string::npos) {
                            error_ += " Please close Milly and restart Milly.exe to download the update automatically.";
                        }
                    }
                    disconnect();
                    sigDisconnected_ = true;
                    return;
                }
                ownSlot_ = w.ownSlot;
                allUnlocked_ = w.openMode;
                isSolo_ = w.isSolo;
                isPvp1v1_ = w.isPvp1v1;
                mirrorRandom_ = w.mirrorRandom;
                fortress_ = w.fortress;
                withAccount_ = w.withAccount;
                isRoomPrivate_ = w.roomPrivate;
                roomCode_ = w.roomCode;
                ready_ = false;
                phase_ = Phase::Lobby;
                statusText_ = isSolo_ ? "Starte Solo-Runde …" : (isPvp1v1_ ? "In der 1v1-Lobby" : "In der Lobby");
            } else if (msg.packetKind == PacketKind::LobbyState) {
                PacketLobbyState lz;
                if (!unpackLobbyState(msg.data.data(), msg.data.size(), lz)) continue;
                if (phase_ == Phase::InGame && lz.inGame && !isSolo_ && lobby_.inGame) {
                    for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
                        if (i == ownSlot_) continue;
                        const LobbyPlayerInfo& oldInfo = lobby_.players[static_cast<std::size_t>(i)];
                        const LobbyPlayerInfo& newInfo = lz.players[static_cast<std::size_t>(i)];
                        if (!oldInfo.occupied && newInfo.occupied && !newInfo.name.empty()) {
                            teammateChangeQueue_.push_back({newInfo.name, true});
                        } else if (oldInfo.occupied && !newInfo.occupied && !oldInfo.name.empty()) {
                            teammateChangeQueue_.push_back({oldInfo.name, false});
                        }
                    }
                }
                lobby_ = lz;
                allUnlocked_ = lz.openMode;
                isRoomPrivate_ = lz.roomPrivate;
                hardcore_ = lz.hardcore;
                isPvp1v1_ = lz.isPvp1v1;
                mirrorRandom_ = lz.mirrorRandom;
                fortress_ = lz.fortress;
                if (!lz.roomCode.empty()) roomCode_ = lz.roomCode;
                if (ownSlot_ >= 0 && ownSlot_ < MAX_COOP_PLAYERS) {
                    ready_ = lz.players[static_cast<std::size_t>(ownSlot_)].ready;
                }
                if (phase_ == Phase::InGame && !lz.inGame) {
                    phase_ = Phase::Lobby;
                    hasSnapshot_ = false;
                    newSnapshotArrived_ = false;
                    lastAppliedPvpMirrorRound_ = -1;
                    renderServerTick_ = 0;
                    renderServerTickFrac_ = 0;
                    hasServerClock_ = false;
                    serverClockOffset_ = 0.0;
                    snapBuffer_.clear();
                    inputHistory_.clear();
                    lastOverdrive_ = PacketOverdriveWorld{};
                    lastBaseWorld_ = PacketBaseWorld{};
                    lastEnemyBatch_ = PacketEnemyBatch{};
                    teammateChangeQueue_.clear();
                    sigReturnedToLobby_ = true;
                }
            } else if (msg.packetKind == PacketKind::RoundStart) {
                PacketRoundStart rs;
                if (!unpackRoundStart(msg.data.data(), msg.data.size(), rs)) continue;
                roundSeed_ = rs.seed;
                allUnlocked_ = rs.openMode;
                ownSlot_ = rs.ownSlot;
                isSolo_ = rs.isSolo;
                hardcore_ = rs.hardcore;
                isPvp1v1_ = rs.isPvp1v1;
                mirrorRandom_ = rs.mirrorRandom;
                fortress_ = rs.fortress;
                lastAppliedPvpMirrorRound_ = -1;
                phase_ = Phase::InGame;
                hasSnapshot_ = false;
                newSnapshotArrived_ = false;
                nextSeq_ = 1;
                lastServerTick_ = 0;
                lastFieldKs_ = PacketFieldKsWorld{}; // v14: new round, new beat count
                lastOverdrive_ = PacketOverdriveWorld{};
                lastBaseWorld_ = PacketBaseWorld{};
                lastEnemyBatch_ = PacketEnemyBatch{};
                renderServerTick_ = 0;
                renderServerTickFrac_ = 0;
                hasServerClock_ = false;
                serverClockOffset_ = 0.0;
                lastWeaponActionSeq_ = 0;
                lastShotSeq_ = 0;
                lastShotLeftSeq_ = 0;
                wasReloading_ = false;
                spectatorSlot_ = -1;
                snapBuffer_.clear();
                inputHistory_.clear();
                for (auto& vp : prediction_) vp = PredictionPoint{};
                pendingNetEvents_.clear();
                pendingNetProgress_.clear();
                teammateChangeQueue_.clear();
                sigRoundStarted_ = true;
            } else if (msg.packetKind == PacketKind::ProgressSync) {
                PacketProgressSync fs;
                if (unpackProgressSync(msg.data.data(), msg.data.size(), fs)) {
                    progressSyncQueue_.push_back(std::move(fs));
                }
            } else if (msg.packetKind == PacketKind::Snapshot) {
                if (phase_ == Phase::InGame) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(msg.data.data(), msg.data.size(), sn)) {
                        // Ignore older snapshots (UDP can reorder).
                        if (lastServerTick_ == 0 ||
                            static_cast<std::int32_t>(sn.serverTick - lastServerTick_) > 0) {
                            // v27: merge overflow enemies from matching PacketEnemyBatch before storing/interpolating.
                            if (sn.hasEnemyBatch && lastEnemyBatch_.serverTick == sn.serverTick &&
                                !lastEnemyBatch_.enemies.empty()) {
                                sn.enemies.insert(sn.enemies.end(), lastEnemyBatch_.enemies.begin(),
                                                  lastEnemyBatch_.enemies.end());
                            }
                            lastServerTick_ = sn.serverTick;
                            lastSnap_ = sn;
                            newSnapshotArrived_ = true;
                            // Server-time-anchored timestamp (smooths UDP arrival jitter via 4% EMA).
                            const double srvTime = static_cast<double>(sn.serverTick) * (1.0 / 60.0);
                            const double offsetNow = timeSec - srvTime;
                            if (!hasServerClock_ || std::fabs(offsetNow - serverClockOffset_) > 0.25) {
                                serverClockOffset_ = offsetNow;
                                hasServerClock_ = true;
                            } else {
                                serverClockOffset_ += (offsetNow - serverClockOffset_) * 0.04;
                            }
                            double t = srvTime + serverClockOffset_;
                            if (!snapBuffer_.empty() && t <= snapBuffer_.back().time) {
                                t = snapBuffer_.back().time + 0.001;
                            }
                            snapBuffer_.push_back({t, std::move(sn)});
                            while (snapBuffer_.size() > 16) snapBuffer_.pop_front();
                        }
                    }
                }
            } else if (msg.packetKind == PacketKind::FieldKsWorld) {
                // v14 (skeleton 29.11.2026): stations, napalm, player sentries, drones ... (newest wins).
                if (phase_ == Phase::InGame) {
                    PacketFieldKsWorld fk;
                    if (unpackFieldKsWorld(msg.data.data(), msg.data.size(), fk) &&
                        static_cast<std::int32_t>(fk.serverTick - lastFieldKs_.serverTick) >= 0) {
                        lastFieldKs_ = std::move(fk);
                    }
                }
            } else if (msg.packetKind == PacketKind::OverdriveWorld) {
                // v18: Overdrive & Chaos world + per-player state (newest wins).
                if (phase_ == Phase::InGame) {
                    PacketOverdriveWorld ow;
                    if (unpackOverdriveWorld(msg.data.data(), msg.data.size(), ow) &&
                        static_cast<std::int32_t>(ow.serverTick - lastOverdrive_.serverTick) >= 0) {
                        lastOverdrive_ = std::move(ow);
                    }
                }
            } else if (msg.packetKind == PacketKind::BaseWorld) {
                // v27: Operation Fortress world state (sectors, pads, break readiness; newest wins).
                if (phase_ == Phase::InGame) {
                    PacketBaseWorld bw;
                    if (unpackBaseWorld(msg.data.data(), msg.data.size(), bw) &&
                        static_cast<std::int32_t>(bw.serverTick - lastBaseWorld_.serverTick) >= 0) {
                        lastBaseWorld_ = std::move(bw);
                    }
                }
            } else if (msg.packetKind == PacketKind::EnemyBatch) {
                // v27: Overflow living enemies (> SNAPSHOT_INLINE_ENEMY_CAP) for the same server tick.
                if (phase_ == Phase::InGame) {
                    PacketEnemyBatch eb;
                    if (unpackEnemyBatch(msg.data.data(), msg.data.size(), eb) &&
                        static_cast<std::int32_t>(eb.serverTick - lastEnemyBatch_.serverTick) >= 0) {
                        const bool lateForCurrentSnap =
                            lastServerTick_ != 0 && eb.serverTick == lastSnap_.serverTick && lastSnap_.hasEnemyBatch &&
                            lastSnap_.enemies.size() <= SNAPSHOT_INLINE_ENEMY_CAP && !eb.enemies.empty();
                        if (lateForCurrentSnap) {
                            lastSnap_.enemies.insert(lastSnap_.enemies.end(), eb.enemies.begin(), eb.enemies.end());
                            if (!snapBuffer_.empty() && snapBuffer_.back().snap.serverTick == eb.serverTick) {
                                snapBuffer_.back().snap.enemies.insert(snapBuffer_.back().snap.enemies.end(),
                                                                       eb.enemies.begin(), eb.enemies.end());
                            }
                            newSnapshotArrived_ = true;
                        }
                        lastEnemyBatch_ = std::move(eb);
                    }
                }
            } else if (msg.packetKind == PacketKind::EventPacket) {
                if (phase_ == Phase::InGame && world) {
                    PacketEvents ep;
                    if (unpackEvent(msg.data.data(), msg.data.size(), ep)) {
                        applyEvents(*world, ep);
                    }
                }
            }
        }
    }
}

void CoopClient::stepInGame(World& world, const Input& input) {
    if (phase_ != Phase::InGame || !world.game()) return;
    Game* game = world.game();

    // 0. Apply newest snapshot cleanly at the 60 Hz tick boundary (never mid-frame!).
    if (newSnapshotArrived_) {
        applySnapshot(world, lastSnap_);
        newSnapshotArrived_ = false;
    }

    // If a 1v1 round just started/swapped sides in this snapshot, immediately use the new
    // round-start facing for both outbound input and local prediction so last round's mouse angle
    // never overwrites spawn orientation.
    Input effectiveInput = input;
    const bool roundFrozen =
        !game->state().pvp.active && game->state().waves.phase == WavePhase::End;
    if (roundFrozen) {
        effectiveInput.buttons = 0;
        effectiveInput.hasFortressCmd = false;
        effectiveInput.hasNapalmOrder = false;
    }
    if (pvpLookSnapPending_) {
        effectiveInput.yaw = pvpLookSnapYaw_;
        effectiveInput.pitch = pvpLookSnapPitch_;
    }

    // 1. Send input with sequence number, rendered server tick (+ sub-tick) & 3 predecessors (redundancy).
    const std::uint32_t seq = nextSeq_++;
    const std::uint32_t targetTick = renderServerTick_ > 0 ? renderServerTick_ : lastServerTick_;
    const std::uint8_t targetTickFrac = renderServerTick_ > 0 ? renderServerTickFrac_ : 0u;
    PacketClientInput ce;
    ce.seq = seq;
    ce.targetTick = targetTick;
    ce.targetTickFrac = targetTickFrac;
    ce.input = effectiveInput;
    ce.history.assign(inputHistory_.begin(), inputHistory_.end());
    ce.spectatorSlot = static_cast<std::int8_t>(spectatorSlot_);
    net_.send(packClientInput(ce), false);

    inputHistory_.push_back({seq, targetTick, effectiveInput, targetTickFrac});
    while (inputHistory_.size() > 3) inputHistory_.pop_front();

    // 2. Locally predict own movement & weapon (0 ms input delay) — skipped once the wave round
    //    has ended (base destroyed, evacuation victory, defeat, or manual end) so gameplay stays
    //    frozen, while step 3 still flushes network events, progress, and publishes WavePhase::End +
    //    baseDestroyed / evacSucceeded to World so the results screen opens cleanly.
    std::vector<Event> combined;
    if (!roundFrozen) {
        const int ammoBefore = game->state().weapon.ammo;
        const int ammoLeftBefore = game->state().weapon.ammoLeft;
        const int ubAmmoBefore = game->state().weapon.underbarrelAmmo;
        const bool reloadingBefore = game->state().weapon.reloading;
        const int activeBefore = game->state().activeWeapon;
        const int fireModeBefore = game->state().weapon.fireMode;
        const bool underbarrelBefore = game->state().weapon.underbarrelActive;
        const float swapBefore = game->state().player.swapRatio;
        const bool knifeBefore = game->state().player.knifeEquipped;
        const bool mortarBefore = game->state().player.mortarAiming;
        const bool napalmBefore = game->state().player.ksAirstrike.napalmAiming;
        const bool sentryBefore = game->state().player.ksTurret.sentryPreview;
        game->stepClientPrediction(effectiveInput);
        const int ammoNow = game->state().weapon.ammo;
        const int ammoLeftNow = game->state().weapon.ammoLeft;
        const int ubAmmoNow = game->state().weapon.underbarrelAmmo;
        const bool reloadingNow = game->state().weapon.reloading;
        if (reloadingBefore != reloadingNow || (wasReloading_ && !reloadingNow) ||
            game->state().activeWeapon != activeBefore || game->state().weapon.fireMode != fireModeBefore ||
            game->state().weapon.underbarrelActive != underbarrelBefore || game->state().player.swapRatio > 0.0f ||
            swapBefore > 0.0f || game->state().player.knifeEquipped != knifeBefore ||
            game->state().player.mortarAiming != mortarBefore ||
            game->state().player.ksAirstrike.napalmAiming != napalmBefore ||
            game->state().player.ksTurret.sentryPreview != sentryBefore || ammoNow > ammoBefore ||
            ammoLeftNow > ammoLeftBefore || ubAmmoNow > ubAmmoBefore) {
            lastWeaponActionSeq_ = seq;
        } else {
            if (ammoNow < ammoBefore || ubAmmoNow < ubAmmoBefore) {
                lastShotSeq_ = seq;
            }
            if (ammoLeftNow < ammoLeftBefore) {
                lastShotLeftSeq_ = seq;
            }
        }
        wasReloading_ = reloadingNow;
        prediction_[seq % prediction_.size()] = {seq, game->state().player.pos};

        for (const Event& e : game->events()) {
            if (isLocallyPredictedEvent(e.kind)) combined.push_back(e);
        }
    }

    // 3. Combine local events (own footsteps, shot sound, reload) + network events.
    for (const Event& e : pendingNetEvents_) combined.push_back(e);
    pendingNetEvents_.clear();

    std::vector<ProgressEvent> progress;
    progress.swap(pendingNetProgress_);
    game->adoptClientEvents(combined, std::move(progress));
    world.finishCoopClientStep(std::move(combined));
}

bool CoopClient::computeInterpWindow(double timeSec, const SnapshotPoint*& a, const SnapshotPoint*& b, float& t) {
    if (phase_ != Phase::InGame || snapBuffer_.empty()) return false;

    const double zielZeit = timeSec - INTERP_VERZOEGERUNG;
    a = &snapBuffer_.front();
    b = &snapBuffer_.front();
    t = 0.0f;

    if (snapBuffer_.size() == 1 || zielZeit <= snapBuffer_.front().time) {
        a = b = &snapBuffer_.front();
        t = 0.0f;
    } else if (zielZeit >= snapBuffer_.back().time) {
        a = b = &snapBuffer_.back();
        t = 1.0f;
    } else {
        for (std::size_t i = 0; i + 1 < snapBuffer_.size(); ++i) {
            if (snapBuffer_[i].time <= zielZeit && zielZeit <= snapBuffer_[i + 1].time) {
                a = &snapBuffer_[i];
                b = &snapBuffer_[i + 1];
                const double span = b->time - a->time;
                t = span > 1.0e-5 ? static_cast<float>(std::clamp((zielZeit - a->time) / span, 0.0, 1.0)) : 1.0f;
                break;
            }
        }
    }

    // Remember exact rendered server tick + sub-tick — reported on shot for server lag compensation!
    const double taktF = static_cast<double>(a->snap.serverTick) +
                         (static_cast<double>(b->snap.serverTick) - static_cast<double>(a->snap.serverTick)) *
                             static_cast<double>(t);
    const double taktKlammer = std::max(0.0, taktF);
    const double taktGanz = std::floor(taktKlammer);
    const double bruch = std::clamp(taktKlammer - taktGanz, 0.0, 1.0);
    renderServerTick_ = static_cast<std::uint32_t>(taktGanz);
    renderServerTickFrac_ = static_cast<std::uint8_t>(std::clamp(std::lround(bruch * 255.0), 0L, 255L));
    return true;
}

void CoopClient::updateRenderTick(double timeSec) {
    const SnapshotPoint* a = nullptr;
    const SnapshotPoint* b = nullptr;
    float t = 0.0f;
    (void)computeInterpWindow(timeSec, a, b, t);
}

namespace {
float mixAngleShort(float a, float b, float t) { return a + angleDiff(a, b) * t; }
float mixFractionForward(float a, float b, float t) {
    if (b >= a && (a > 0.0f || b > 0.0f)) return lerp(a, b, t);
    return b;
}
} // namespace

void CoopClient::interpolateForFrame(WorldState& state, double timeSec) {
    const SnapshotPoint* a = nullptr;
    const SnapshotPoint* b = nullptr;
    float t = 0.0f;
    if (!computeInterpWindow(timeSec, a, b, t)) return;
    const double targetTime = timeSec - INTERP_VERZOEGERUNG;

    GameState& gs = state.game;

    // 0. Server-driven own animations (armor plate, knife, grenade throw, stim, pickup)
    //    interpolated at full monitor refresh rate (165-330 FPS) instead of 30 Hz steps!
    gs.player.plateRatio = mixFractionForward(a->snap.player.plateRatio, b->snap.player.plateRatio, t);
    gs.player.knifeRatio = mixFractionForward(a->snap.player.knifeRatio, b->snap.player.knifeRatio, t);
    gs.player.throwRatio = mixFractionForward(a->snap.player.throwRatio, b->snap.player.throwRatio, t);
    gs.player.grenadeCook = mixFractionForward(a->snap.player.grenadeCook, b->snap.player.grenadeCook, t);
    gs.player.stimRatio = mixFractionForward(a->snap.player.stimRatio, b->snap.player.stimRatio, t);
    gs.player.revivingRatio = mixFractionForward(a->snap.player.revivingRatio, b->snap.player.revivingRatio, t);
    gs.player.reviveProgress =
        mixFractionForward(a->snap.player.reviveProgress, b->snap.player.reviveProgress, t);
    gs.player.stunRemaining = (b->snap.player.stunRemaining > a->snap.player.stunRemaining)
                                     ? b->snap.player.stunRemaining
                                     : lerp(a->snap.player.stunRemaining, b->snap.player.stunRemaining, t);
    gs.player.empRemaining = (b->snap.player.empRemaining > a->snap.player.empRemaining)
                                 ? b->snap.player.empRemaining
                                 : lerp(a->snap.player.empRemaining, b->snap.player.empRemaining, t);
    gs.player.sentryLockActive = b->snap.player.sentryLockActive;

    // 0b. Wave timers (wave announcement, countdown 5..1, gate announcement, sub-objective) interpolated
    //     at full frame rate so the large overlays in co-op don't stutter at 30 Hz.
    {
        const WaveState& wa = a->snap.waves;
        const WaveState& wb = b->snap.waves;
        if (a != b && wa.phase == wb.phase && wa.wave == wb.wave) {
            gs.waves = wb;
            gs.waves.remaining = lerp(wa.remaining, wb.remaining, t);
            gs.waves.time = lerp(wa.time, wb.time, t);
            if (wb.sinceWaveStart >= wa.sinceWaveStart) {
                gs.waves.sinceWaveStart = lerp(wa.sinceWaveStart, wb.sinceWaveStart, t);
            }
            if (wa.gate == wb.gate && wb.sinceGate >= wa.sinceGate) {
                gs.waves.sinceGate = lerp(wa.sinceGate, wb.sinceGate, t);
            }
            if (wb.sinceCheckpoint >= wa.sinceCheckpoint) {
                gs.waves.sinceCheckpoint = lerp(wa.sinceCheckpoint, wb.sinceCheckpoint, t);
            }
            if (wa.uavRemaining > 0.0f && wb.uavRemaining > 0.0f && wb.uavRemaining <= wa.uavRemaining) {
                gs.waves.uavRemaining = lerp(wa.uavRemaining, wb.uavRemaining, t);
            }
            for (std::size_t i = 0; i < gs.waves.gateSince.size(); ++i) {
                if (wb.gateSince[i] >= wa.gateSince[i]) {
                    gs.waves.gateSince[i] = lerp(wa.gateSince[i], wb.gateSince[i], t);
                }
            }
        } else if (targetTime > b->time && wb.phase != WavePhase::Off && wb.phase != WavePhase::End) {
            // Minimal time offset on packet jitter (at most 60 ms) gently counted forward so no stall occurs.
            const float extra = static_cast<float>(std::clamp(targetTime - b->time, 0.0, 0.06));
            gs.waves = wb;
            if (wb.phase == WavePhase::Prep || wb.phase == WavePhase::Break) {
                gs.waves.remaining = std::max(0.0f, wb.remaining - extra);
            }
            gs.waves.time = wb.time + extra;
            gs.waves.sinceWaveStart = wb.sinceWaveStart + extra;
            gs.waves.sinceGate = wb.sinceGate + extra;
            gs.waves.sinceCheckpoint = wb.sinceCheckpoint + extra;
            for (float& ts : gs.waves.gateSince) ts += extra;
        }
    }

    // 1. Interpolate teammates smoothly.
    gs.teammates = b->snap.teammates;
    if (a != b) {
        for (TeammateState& mb : gs.teammates) {
            for (const TeammateState& ma : a->snap.teammates) {
                if (ma.slot != mb.slot) continue;
                if (length(mb.pos - ma.pos) < 4.5f) {
                    mb.pos = lerp(ma.pos, mb.pos, t);
                    mb.yaw = mixAngleShort(ma.yaw, mb.yaw, t);
                    mb.pitch = lerp(ma.pitch, mb.pitch, t);
                    mb.crouchRatio = lerp(ma.crouchRatio, mb.crouchRatio, t);
                    mb.sprintRatio = lerp(ma.sprintRatio, mb.sprintRatio, t);
                    mb.adsRatio = lerp(ma.adsRatio, mb.adsRatio, t);
                    mb.stepPhase = lerp(ma.stepPhase, mb.stepPhase, t);
                    mb.reloadRatio = (ma.reloading && mb.reloading && ma.activeWeaponKind == mb.activeWeaponKind)
                                         ? mixFractionForward(ma.reloadRatio, mb.reloadRatio, t)
                                         : mb.reloadRatio;
                    mb.muzzleFlash = mb.muzzleFlash > ma.muzzleFlash
                                         ? mb.muzzleFlash
                                         : lerp(ma.muzzleFlash, mb.muzzleFlash, t);
                    mb.muzzleFlashLeft = mb.muzzleFlashLeft > ma.muzzleFlashLeft
                                             ? mb.muzzleFlashLeft
                                             : lerp(ma.muzzleFlashLeft, mb.muzzleFlashLeft, t);
                }
                break;
            }
        }
    }

    // 1b. Interpolate spectated player (1st-person spectator mode) at full frame rate.
    gs.spectator = b->snap.spectator;
    if (a != b && a->snap.spectator.active && b->snap.spectator.active &&
        a->snap.spectator.slot == b->snap.spectator.slot) {
        const SpectatorState& za = a->snap.spectator;
        const SpectatorState& zb = b->snap.spectator;
        SpectatorState& zd = gs.spectator;
        const PlayerState& sa = za.player;
        const PlayerState& sb = zb.player;
        PlayerState& sd = zd.player;

        if (length(sb.pos - sa.pos) < 4.5f) sd.pos = lerp(sa.pos, sb.pos, t);
        sd.eyeHeight = lerp(sa.eyeHeight, sb.eyeHeight, t);
        sd.yaw = mixAngleShort(sa.yaw, sb.yaw, t);
        sd.pitch = lerp(sa.pitch, sb.pitch, t);
        sd.recoilYaw = lerp(sa.recoilYaw, sb.recoilYaw, t);
        sd.recoilPitch = lerp(sa.recoilPitch, sb.recoilPitch, t);
        sd.crouchRatio = lerp(sa.crouchRatio, sb.crouchRatio, t);
        sd.sprintRatio = lerp(sa.sprintRatio, sb.sprintRatio, t);
        sd.adsRatio = lerp(sa.adsRatio, sb.adsRatio, t);
        sd.breath = lerp(sa.breath, sb.breath, t);
        if (sa.inspect > 0.0f && sb.inspect >= sa.inspect) sd.inspect = lerp(sa.inspect, sb.inspect, t);
        sd.plateRatio = mixFractionForward(sa.plateRatio, sb.plateRatio, t);
        sd.knifeRatio = mixFractionForward(sa.knifeRatio, sb.knifeRatio, t);
        sd.throwRatio = mixFractionForward(sa.throwRatio, sb.throwRatio, t);
        sd.grenadeCook = mixFractionForward(sa.grenadeCook, sb.grenadeCook, t);
        sd.stimRatio = mixFractionForward(sa.stimRatio, sb.stimRatio, t);
        sd.mantleRatio = (sa.mantling && sb.mantling) ? mixFractionForward(sa.mantleRatio, sb.mantleRatio, t)
                                                        : sb.mantleRatio;
        sd.swapRatio = mixFractionForward(sa.swapRatio, sb.swapRatio, t);
        sd.revivingRatio = mixFractionForward(sa.revivingRatio, sb.revivingRatio, t);
        sd.reviveProgress = mixFractionForward(sa.reviveProgress, sb.reviveProgress, t);
        sd.stunRemaining = (sb.stunRemaining > sa.stunRemaining) ? sb.stunRemaining : lerp(sa.stunRemaining, sb.stunRemaining, t);
        sd.empRemaining = (sb.empRemaining > sa.empRemaining) ? sb.empRemaining : lerp(sa.empRemaining, sb.empRemaining, t);
        sd.sentryLockActive = sb.sentryLockActive;
        if (sa.mortarAiming && sb.mortarAiming && sa.mortarTargetValid && sb.mortarTargetValid) {
            sd.mortarTargetPos = lerp(sa.mortarTargetPos, sb.mortarTargetPos, t);
        }

        const WeaponState& wa = za.weapon;
        const WeaponState& wb = zb.weapon;
        WeaponState& wd = zd.weapon;
        wd.reloadRatio = (wa.reloading && wb.reloading) ? mixFractionForward(wa.reloadRatio, wb.reloadRatio, t)
                                                           : wb.reloadRatio;
        if (wa.reloading && wb.reloading && wb.reloadTime >= wa.reloadTime) {
            wd.reloadTime = lerp(wa.reloadTime, wb.reloadTime, t);
        }
        if (wa.weaponClass == wb.weaponClass) {
            wd.pumpRatio = mixFractionForward(wa.pumpRatio, wb.pumpRatio, t);
        }
        wd.bipodRatio = lerp(wa.bipodRatio, wb.bipodRatio, t);
        wd.spreadDeg = lerp(wa.spreadDeg, wb.spreadDeg, t);
        wd.muzzleFlash = wb.muzzleFlash > wa.muzzleFlash
                             ? wb.muzzleFlash
                             : lerp(wa.muzzleFlash, wb.muzzleFlash, t);
        wd.muzzleFlashLeft = wb.muzzleFlashLeft > wa.muzzleFlashLeft
                                 ? wb.muzzleFlashLeft
                                 : lerp(wa.muzzleFlashLeft, wb.muzzleFlashLeft, t);
        if (zd.activeWeapon >= 0 && zd.activeWeapon < STATE_WEAPON_SLOTS) {
            zd.weaponSlots[static_cast<std::size_t>(zd.activeWeapon)] = wd;
        }

        const ViewState& aa = za.view;
        const ViewState& ab = zb.view;
        ViewState& ad = zd.view;
        ad.bobPhase = mixAngleShort(aa.bobPhase, ab.bobPhase, t);
        ad.bobStrength = lerp(aa.bobStrength, ab.bobStrength, t);
        ad.swayYaw = lerp(aa.swayYaw, ab.swayYaw, t);
        ad.swayPitch = lerp(aa.swayPitch, ab.swayPitch, t);
        ad.weaponKick = ab.weaponKick > aa.weaponKick ? ab.weaponKick : lerp(aa.weaponKick, ab.weaponKick, t);
        ad.cameraKick = ab.cameraKick > aa.cameraKick ? ab.cameraKick : lerp(aa.cameraKick, ab.cameraKick, t);
        ad.cameraRoll = lerp(aa.cameraRoll, ab.cameraRoll, t);
        ad.landing = ab.landing > aa.landing ? ab.landing : lerp(aa.landing, ab.landing, t);
    }

    // 2. Interpolate living enemies smoothly between Snapshot A and B.
    std::size_t maxIdx = gs.soldiers.size();
    for (const auto& ge : b->snap.enemies) maxIdx = std::max<std::size_t>(maxIdx, static_cast<std::size_t>(ge.index) + 1);
    if (gs.soldiers.size() < maxIdx) gs.soldiers.resize(maxIdx);
    if (enemyMove_.size() < maxIdx) enemyMove_.resize(maxIdx);
    for (SoldierState& g : gs.soldiers) {
        g.alive = false;
        g.corpse = false;
    }
    for (const auto& geb : b->snap.enemies) {
        SoldierState dst = geb.state;
        dst.alive = true;
        // M5e: until a new value arrives, keep the last computed run direction (e.g. if a snapshot
        // arrives late and there is no pair to compute from). Otherwise legs would briefly snap to straight.
        dst.move = enemyMove_[geb.index];
        if (a != b) {
            for (const auto& gea : a->snap.enemies) {
                if (gea.index != geb.index) continue;
                if (length(geb.state.figure.pos - gea.state.figure.pos) < 4.0f) {
                    dst.figure.pos = lerp(gea.state.figure.pos, geb.state.figure.pos, t);
                    dst.figure.yaw = mixAngleShort(gea.state.figure.yaw, geb.state.figure.yaw, t);
                    dst.figure.walkPhase = mixAngleShort(gea.state.figure.walkPhase, geb.state.figure.walkPhase, t);
                    dst.figure.stride = lerp(gea.state.figure.stride, geb.state.figure.stride, t);
                    dst.figure.aim = lerp(gea.state.figure.aim, geb.state.figure.aim, t);
                    dst.figure.crouch = lerp(gea.state.figure.crouch, geb.state.figure.crouch, t);
                    dst.figure.flinch = lerp(gea.state.figure.flinch, geb.state.figure.flinch, t);
                    dst.teleportEffect = (geb.state.teleportEffect > gea.state.teleportEffect)
                                             ? geb.state.teleportEffect
                                             : lerp(gea.state.teleportEffect, geb.state.teleportEffect, t);
                    dst.katanaFraction = mixFractionForward(gea.state.katanaFraction, geb.state.katanaFraction, t);
                    dst.droneHpFraction = lerp(gea.state.droneHpFraction, geb.state.droneHpFraction, t);
                    dst.helmetHpFraction =
                        (geb.state.helmet && gea.state.helmet) ? lerp(gea.state.helmetHpFraction, geb.state.helmetHpFraction, t)
                                                               : geb.state.helmetHpFraction;
                    if (gea.state.type == geb.state.type &&
                        std::fabs(geb.state.maxHealth - gea.state.maxHealth) < 1.0f) {
                        dst.health = lerp(gea.state.health, geb.state.health, t);
                    }
                    // M5e: Run direction for visuals (strafe and backward steps). Not in packet,
                    // so derived from displacement between snapshots (using server time, not arrival time).
                    if (b->snap.serverTick > a->snap.serverTick) {
                        const float span =
                            static_cast<float>(b->snap.serverTick - a->snap.serverTick) * static_cast<float>(TICK_DURATION);
                        const Vec3 delta = geb.state.figure.pos - gea.state.figure.pos;
                        dst.move = Vec3{delta.x, 0.0f, delta.z} * (1.0f / span);
                        enemyMove_[geb.index] = dst.move;
                    }
                }
                break;
            }
        }
        gs.soldiers[geb.index] = dst;
    }

    // 3. Interpolate flying grenades smoothly (matched by same kind & nearest position,
    //    so newly thrown or just-exploded grenades don't break interpolation of the others).
    gs.grenades = b->snap.grenades;
    if (a != b && !a->snap.grenades.empty() && !gs.grenades.empty()) {
        std::vector<bool> used(a->snap.grenades.size(), false);
        for (auto& gb : gs.grenades) {
            std::size_t bestIdx = a->snap.grenades.size();
            float bestDist = 4.5f;
            for (std::size_t j = 0; j < a->snap.grenades.size(); ++j) {
                if (used[j]) continue;
                const auto& ga = a->snap.grenades[j];
                if (ga.kind != gb.kind) continue;
                const float d = length(gb.pos - ga.pos);
                if (d < bestDist) {
                    bestDist = d;
                    bestIdx = j;
                }
            }
            if (bestIdx < a->snap.grenades.size()) {
                used[bestIdx] = true;
                gb.pos = lerp(a->snap.grenades[bestIdx].pos, gb.pos, t);
                if (gb.kind == GRENADE_SHURIKEN && gb.spin >= a->snap.grenades[bestIdx].spin) {
                    gb.spin = lerp(a->snap.grenades[bestIdx].spin, gb.spin, t);
                }
            }
        }
    }

    // 4. Interpolate active sentry guns smoothly between Snapshot A and B (head rotation, laser & deploy).
    gs.sentries = b->snap.sentries;
    if (a != b && !a->snap.sentries.empty() && !gs.sentries.empty()) {
        for (SentryState& sb : gs.sentries) {
            for (const SentryState& sa : a->snap.sentries) {
                if (sa.id != sb.id) continue;
                sb.yaw = mixAngleShort(sa.yaw, sb.yaw, t);
                sb.pitch = lerp(sa.pitch, sb.pitch, t);
                sb.deployFraction = mixFractionForward(sa.deployFraction, sb.deployFraction, t);
                sb.hitFlash = (sb.hitFlash > sa.hitFlash) ? sb.hitFlash : lerp(sa.hitFlash, sb.hitFlash, t);
                sb.muzzleFlash =
                    (sb.muzzleFlash > sa.muzzleFlash) ? sb.muzzleFlash : lerp(sa.muzzleFlash, sb.muzzleFlash, t);
                if (sa.laserOn && sb.laserOn) {
                    sb.laserEnd = lerp(sa.laserEnd, sb.laserEnd, t);
                }
                break;
            }
        }
    }

    // 5. Interpolate Commander VEX smoothly (HP, shield & napalm remaining).
    gs.vex = b->snap.vex;
    if (a != b && a->snap.vex.active && b->snap.vex.active) {
        gs.vex.health = lerp(a->snap.vex.health, b->snap.vex.health, t);
        gs.vex.shield = lerp(a->snap.vex.shield, b->snap.vex.shield, t);
        if (b->snap.vex.napalmRem <= a->snap.vex.napalmRem) {
            gs.vex.napalmRem = lerp(a->snap.vex.napalmRem, b->snap.vex.napalmRem, t);
        }
    }
}

} // namespace milly
