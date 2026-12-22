#include "core/game_state.h"

#include <cmath>

namespace milly {

const char* medalName(Medal m) {
    switch (m) {
    case Medal::Collateral: return "Collateral";
    case Medal::Longshot: return "Long Shot";
    case Medal::Wallbang: return "Wallkill";
    case Medal::Headhunter: return "Headhunter";
    case Medal::Silent: return "Silent";
    case Medal::Fireworks: return "Fireworks";
    case Medal::DirectHit: return "Bullseye";
    case Medal::CloseCall: return "On a Knife's Edge";
    case Medal::OnTheMove: return "On the Move";
    case Medal::CanOpener: return "Can Opener";
    case Medal::LastRound: return "Last Bullet";
    case Medal::OneShot: return "One-Shot Wonder";
    case Medal::Quickscope: return "Lightning Shot";
    case Medal::Quickdraw: return "Quick Draw";
    case Medal::SmokeGhost: return "Smoke Ghost";
    case Medal::UnderbarrelAce: return "Underbarrel Ace";
    case Medal::Defused: return "Defused";
    case Medal::ChainReaction: return "Chain Reaction";
    case Medal::ThroughTheVisor: return "Through the Sights";
    case Medal::CounterSniper: return "Counter-Sniper";
    case Medal::TankBuster: return "Tank Buster";
    case Medal::ShortCircuit: return "Short Circuit";
    case Medal::Dismantled: return "Dismantled";
    case Medal::DeathFromAbove: return "Death from Above";
    case Medal::Parkour: return "Parkour Kill";
    case Medal::Blinded: return "Blinded!";
    case Medal::Trap: return "Trap Triggered";
    case Medal::Pyromaniac: return "Firebug";
    case Medal::Untouchable: return "Untouchable";
    case Medal::NightHunter: return "Night Hunter";
    case Medal::RiskTaker: return "Risk Master";
    case Medal::GuardianAngel: return "Guardian Angel";
    case Medal::LastBreath: return "On Your Last Breath";
    case Medal::Extracted: return "Extracted";
    case Medal::OverdriveVeteran: return "Overdrive Veteran";
    case Medal::Crowned: return "Crowned";
    case Medal::DuelChampion: return "Duel Champion";
    case Medal::ClownSurvivor: return "Clown Survivor";
    case Medal::DoubleChaos: return "Double Chaos";
    case Medal::FortressArchitect: return "Fortress Architect";
    case Medal::SectorBreacher: return "Sector Breacher";
    case Medal::HeavyOrdnance: return "Heavy Ordnance";
    case Medal::IronBastion: return "Iron Bastion";
    case Medal::BrrrtOperator: return "BRRRT Operator";
    case Medal::PackAlpha: return "Pack Alpha";
    }
    return "?";
}

const char* medalId(Medal m) {
    switch (m) {
    case Medal::Collateral: return "collateral";
    case Medal::Longshot: return "long_shot";
    case Medal::Wallbang: return "wallbang";
    case Medal::Headhunter: return "headhunter";
    case Medal::Silent: return "silent";
    case Medal::Fireworks: return "fireworks";
    case Medal::DirectHit: return "bullseye";
    case Medal::CloseCall: return "knife_edge";
    case Medal::OnTheMove: return "on_the_move";
    case Medal::CanOpener: return "can_opener";
    case Medal::LastRound: return "last_round";
    case Medal::OneShot: return "one_shot_wonder";
    case Medal::Quickscope: return "snapshot";
    case Medal::Quickdraw: return "quick_draw";
    case Medal::SmokeGhost: return "smoke_ghost";
    case Medal::UnderbarrelAce: return "underbarrel_ace";
    case Medal::Defused: return "defused";
    case Medal::ChainReaction: return "chain_reaction";
    case Medal::ThroughTheVisor: return "through_sights";
    case Medal::CounterSniper: return "counter_sniper";
    case Medal::TankBuster: return "tank_cracker";
    case Medal::ShortCircuit: return "short_circuit";
    case Medal::Dismantled: return "dismantled";
    case Medal::DeathFromAbove: return "death_from_above";
    case Medal::Parkour: return "parkour";
    case Medal::Blinded: return "blinded";
    case Medal::Trap: return "trap";
    case Medal::Pyromaniac: return "firebug";
    case Medal::Untouchable: return "untouchable";
    case Medal::NightHunter: return "night_hunter";
    case Medal::RiskTaker: return "risk_winner";
    case Medal::GuardianAngel: return "guardian_angel";
    case Medal::LastBreath: return "last_breath";
    case Medal::Extracted: return "extracted";
    case Medal::OverdriveVeteran: return "overdrive_veteran";
    case Medal::Crowned: return "crowned";
    case Medal::DuelChampion: return "duel_champion";
    case Medal::ClownSurvivor: return "clown_survivor";
    case Medal::DoubleChaos: return "double_chaos";
    case Medal::FortressArchitect: return "fortress_architect";
    case Medal::SectorBreacher: return "sector_breacher";
    case Medal::HeavyOrdnance: return "heavy_ordnance";
    case Medal::IronBastion: return "iron_bastion";
    case Medal::BrrrtOperator: return "brrrt_operator";
    case Medal::PackAlpha: return "pack_alpha";
    }
    return "?";
}

const char* enemyTypeName(EnemyType type) {
    switch (type) {
    case EnemyType::Soldier: return "Soldier";
    case EnemyType::Rusher: return "Rusher";
    case EnemyType::Armored: return "Heavy";
    case EnemyType::Juggernaut: return "Juggernaut";
    case EnemyType::Infiltrator: return "Infiltrator";
    case EnemyType::Grenadier: return "Grenadier";
    case EnemyType::Sniper: return "Sniper";
    case EnemyType::Bomber: return "Bomber";
    case EnemyType::Shieldbearer: return "Shieldbearer";
    case EnemyType::Pyro: return "Pyromaniac";
    case EnemyType::Phantom: return "Phantom";
    case EnemyType::Technician: return "Technician";
    case EnemyType::CommanderVex: return "Commander VEX";
    case EnemyType::K9: return "K9 Dog";
    }
    return "Unknown";
}

const char* downedCauseName(DownedCause cause) {
    switch (cause) {
    case DownedCause::Unknown: return "Unknown";
    case DownedCause::EnemyGunfire: return "Gunfire";
    case DownedCause::EnemyMelee: return "Melee";
    case DownedCause::EnemyGrenade: return "Grenade";
    case DownedCause::EnemyBomber: return "Bomber Blast";
    case DownedCause::EnemyFlamethrower: return "Flamethrower";
    case DownedCause::EnemyPyroTank: return "Pyro Tank";
    case DownedCause::EnemyShuriken: return "Shuriken";
    case DownedCause::EnemyEmp: return "EMP";
    case DownedCause::EnemySentry: return "Sentry";
    case DownedCause::EnemyFire: return "Enemy Fire";
    case DownedCause::VexLaser: return "VEX Laser";
    case DownedCause::VexRocket: return "VEX Rocket";
    case DownedCause::VexShockwave: return "VEX Shockwave";
    case DownedCause::VexNapalm: return "VEX Napalm";
    case DownedCause::Barrel: return "Explosive Barrel";
    case DownedCause::SelfGrenade: return "Self Grenade";
    case DownedCause::SelfFire: return "Self Molotov";
    case DownedCause::SelfC4: return "Self C4";
    case DownedCause::SelfClaymore: return "Self Claymore";
    case DownedCause::SelfLauncher: return "Self Launcher";
    case DownedCause::SelfRocket: return "Self RPG";
    case DownedCause::SelfMortar: return "Self Mortar";
    case DownedCause::SelfNapalm: return "Self Napalm";
    case DownedCause::FriendlyFire: return "Friendly Fire";
    case DownedCause::BledOut: return "Bled Out";
    case DownedCause::ToxicFog: return "Toxic Fog";
    case DownedCause::ArtilleryPanic: return "Artillery Panic";
    case DownedCause::Bloodlust: return "Bloodlust";
    case DownedCause::EnemyK9: return "K9 Bite";
    }
    return "Unknown";
}

MedalTier medalTier(Medal m) {
    switch (m) {
    case Medal::Collateral:
    case Medal::Headhunter:
    case Medal::ChainReaction:
    case Medal::TankBuster:
    case Medal::Dismantled:
    case Medal::Untouchable:
    case Medal::RiskTaker:
    case Medal::LastBreath:
    case Medal::OverdriveVeteran:
    case Medal::DoubleChaos:
    case Medal::HeavyOrdnance:
    case Medal::IronBastion:
        return MedalTier::Gold;
    case Medal::Longshot:
    case Medal::Wallbang:
    case Medal::Silent:
    case Medal::Fireworks:
    case Medal::DirectHit:
    case Medal::CanOpener:
    case Medal::Quickscope:
    case Medal::SmokeGhost:
    case Medal::Defused:
    case Medal::ThroughTheVisor:
    case Medal::CounterSniper:
    case Medal::ShortCircuit:
    case Medal::Pyromaniac:
    case Medal::NightHunter:
    case Medal::GuardianAngel:
    case Medal::Extracted:
    case Medal::Crowned:
    case Medal::FortressArchitect:
    case Medal::SectorBreacher:
    case Medal::BrrrtOperator:
        return MedalTier::Silver;
    default:
        return MedalTier::Bronze;
    }
}

const char* gateName(int gate) {
    switch (gate) {
    case 0: return "North Gate";
    case 1: return "East Gate";
    case 2: return "South Gate";
    case 3: return "West Gate";
    }
    return "";
}

int streakTier(int kills) {
    if (kills < 2) return 0;
    if (kills <= 12) return kills - 1;
    if (kills <= 14) return 12;
    if (kills <= 19) return 13;
    if (kills <= 24) return 14;
    return 15;
}

const char* streakName(int kills) {
    switch (streakTier(kills)) {
    case 1: return "Double Kill";
    case 2: return "Triple Kill";
    case 3: return "Quad Kill";
    case 4: return "Rampage";
    case 5: return "Unstoppable";
    case 6: return "Dominating";
    case 7: return "Mega Kill";
    case 8: return "Ultra Kill";
    case 9: return "Monster Kill";
    case 10: return "Ludicrous";
    case 11: return "Godlike";
    case 12: return "Beyond Godlike";
    case 13: return "Extinction";
    case 14: return "Apocalypse";
    case 15: return "Ascended";
    default: return "";
    }
}

std::vector<RoundAward> computeRoundAwards(const std::vector<RoundAwardPlayer>& players,
                                           bool coop, int maxCards) {
    std::vector<RoundAward> result;
    if (players.empty() || maxCards <= 0) return result;

    struct Candidate {
        RoundAward award;
        std::size_t playerIndex = 0;
    };
    std::vector<Candidate> candidates;

    auto addBest = [&](RoundAwardKind kind, auto valFn, auto secFn, int minVal) {
        std::size_t bestIdx = players.size();
        int bestVal = minVal - 1;
        int bestTie = -1;
        for (std::size_t i = 0; i < players.size(); ++i) {
            const int v = valFn(players[i]);
            if (v < minVal) continue;
            const int tie = players[i].kills;
            if (bestIdx == players.size() || v > bestVal || (v == bestVal && tie > bestTie)) {
                bestIdx = i;
                bestVal = v;
                bestTie = tie;
            }
        }
        if (bestIdx < players.size()) {
            RoundAward a;
            a.kind = kind;
            a.playerName = players[bestIdx].name;
            a.value = bestVal;
            a.secondaryValue = secFn(players[bestIdx]);
            candidates.push_back({std::move(a), bestIdx});
        }
    };

    if (coop) {
        addBest(
            RoundAwardKind::Medic,
            [](const RoundAwardPlayer& p) { return p.revives; },
            [](const RoundAwardPlayer& p) { return p.saviorKills; }, 1);
        // TeamPlayer: scores assists + saviorKills together, displays assists as primary and saviorKills as secondary.
        {
            std::size_t bestIdx = players.size();
            int bestPoints = 0;
            int bestTie = -1;
            for (std::size_t i = 0; i < players.size(); ++i) {
                const int points = players[i].assists + players[i].saviorKills;
                if (points < 1) continue;
                const int tie = players[i].kills;
                if (bestIdx == players.size() || points > bestPoints || (points == bestPoints && tie > bestTie)) {
                    bestIdx = i;
                    bestPoints = points;
                    bestTie = tie;
                }
            }
            if (bestIdx < players.size()) {
                RoundAward a;
                a.kind = RoundAwardKind::TeamPlayer;
                a.playerName = players[bestIdx].name;
                a.value = players[bestIdx].assists;
                a.secondaryValue = players[bestIdx].saviorKills;
                candidates.push_back({std::move(a), bestIdx});
            }
        }
    }
    addBest(
        RoundAwardKind::DuelKing,
        [](const RoundAwardPlayer& p) { return p.duelWins; },
        [](const RoundAwardPlayer& p) { return p.maxCrownStacks; }, 1);
    addBest(
        RoundAwardKind::CrownBearer,
        [](const RoundAwardPlayer& p) { return p.maxCrownStacks; },
        [](const RoundAwardPlayer& p) { return p.duelWins; }, 1);
    addBest(
        RoundAwardKind::ChaosMagnet,
        [](const RoundAwardPlayer& p) { return p.mysteryCrates; },
        [](const RoundAwardPlayer& p) { return p.kills; }, 1);
    addBest(
        RoundAwardKind::MasterEngineer,
        [](const RoundAwardPlayer& p) { return p.fortressStructuresBuilt; },
        [](const RoundAwardPlayer& p) { return p.fortressKills; }, 2);
    addBest(
        RoundAwardKind::FortressDefender,
        [](const RoundAwardPlayer& p) { return p.fortressKills; },
        [](const RoundAwardPlayer& p) { return p.fortressStructuresBuilt; }, 5);
    addBest(
        RoundAwardKind::HeavyGunner,
        [](const RoundAwardPlayer& p) { return p.heavyCannonKills; },
        [](const RoundAwardPlayer& p) { return p.fortressKills; }, 3);
    addBest(
        RoundAwardKind::Headhunter,
        [](const RoundAwardPlayer& p) { return p.headshots; },
        [](const RoundAwardPlayer& p) { return p.kills; }, 1);
    addBest(
        RoundAwardKind::Demolitionist,
        [](const RoundAwardPlayer& p) { return p.explosionKills; },
        [](const RoundAwardPlayer&) { return 0; }, 1);
    addBest(
        RoundAwardKind::SpecialistHunter,
        [](const RoundAwardPlayer& p) { return p.specialistKills; },
        [](const RoundAwardPlayer&) { return 0; }, 1);

    // Unbreakable: least damage taken among actively fighting players.
    {
        std::size_t bestIdx = players.size();
        int bestDmg = 0;
        int bestKills = -1;
        for (std::size_t i = 0; i < players.size(); ++i) {
            const RoundAwardPlayer& p = players[i];
            if (p.kills <= 0 && p.damage < 100) continue;
            if (!coop && p.wave < 2) continue;
            if (bestIdx == players.size() || p.damageTaken < bestDmg ||
                (p.damageTaken == bestDmg && p.kills > bestKills)) {
                bestIdx = i;
                bestDmg = p.damageTaken;
                bestKills = p.kills;
            }
        }
        if (bestIdx < players.size()) {
            RoundAward a;
            a.kind = RoundAwardKind::Unbreakable;
            a.playerName = players[bestIdx].name;
            a.value = std::max(players[bestIdx].damageTaken, 0);
            a.secondaryValue = players[bestIdx].wave;
            candidates.push_back({std::move(a), bestIdx});
        }
    }

    addBest(
        RoundAwardKind::DamageLeader,
        [](const RoundAwardPlayer& p) { return p.damage; },
        [](const RoundAwardPlayer&) { return 0; }, 100);

    // In co-op, highlight distinct players first, then fill up to maxCards.
    std::vector<bool> assigned(candidates.size(), false);
    if (coop && players.size() > 1) {
        std::vector<bool> playerSeen(players.size(), false);
        for (std::size_t i = 0; i < candidates.size() && static_cast<int>(result.size()) < maxCards; ++i) {
            if (playerSeen[candidates[i].playerIndex]) continue;
            playerSeen[candidates[i].playerIndex] = true;
            assigned[i] = true;
            result.push_back(candidates[i].award);
        }
    }
    for (std::size_t i = 0; i < candidates.size() && static_cast<int>(result.size()) < maxCards; ++i) {
        if (assigned[i]) continue;
        result.push_back(candidates[i].award);
    }
    return result;
}

namespace {

PlayerState lerpPlayer(const PlayerState& a, const PlayerState& b, float t) {
    PlayerState s = b; // discrete flags come from the new tick
    if (length(b.pos - a.pos) < 3.0f) s.pos = lerp(a.pos, b.pos, t);
    s.vel = lerp(a.vel, b.vel, t);
    s.moving = lerp(a.moving, b.moving, t);
    s.eyeHeight = lerp(a.eyeHeight, b.eyeHeight, t);
    s.yaw = lerp(a.yaw, b.yaw, t);
    s.pitch = lerp(a.pitch, b.pitch, t);
    s.recoilYaw = lerp(a.recoilYaw, b.recoilYaw, t);
    s.recoilPitch = lerp(a.recoilPitch, b.recoilPitch, t);
    s.swayYaw = lerp(a.swayYaw, b.swayYaw, t);
    s.swayPitch = lerp(a.swayPitch, b.swayPitch, t);
    s.breath = lerp(a.breath, b.breath, t);
    s.crouchRatio = lerp(a.crouchRatio, b.crouchRatio, t);
    s.adsRatio = lerp(a.adsRatio, b.adsRatio, t);
    s.sprintRatio = lerp(a.sprintRatio, b.sprintRatio, t);
    s.swapRatio = lerp(a.swapRatio, b.swapRatio, t);
    if (a.mantling && b.mantling) s.mantleRatio = lerp(a.mantleRatio, b.mantleRatio, t);
    s.health = lerp(a.health, b.health, t);
    if (b.reviveShieldRemaining <= a.reviveShieldRemaining) s.reviveShieldRemaining = lerp(a.reviveShieldRemaining, b.reviveShieldRemaining, t);
    if (a.inspect > 0.0f && b.inspect >= a.inspect) s.inspect = lerp(a.inspect, b.inspect, t);
    if (b.inspectReturn <= a.inspectReturn) s.inspectReturn = lerp(a.inspectReturn, b.inspectReturn, t);
    if (a.stimRatio > 0.0f && b.stimRatio <= a.stimRatio) s.stimRatio = lerp(a.stimRatio, b.stimRatio, t);
    if (b.overdriveRemaining <= a.overdriveRemaining) s.overdriveRemaining = lerp(a.overdriveRemaining, b.overdriveRemaining, t);
    if (b.stunRemaining <= a.stunRemaining) s.stunRemaining = lerp(a.stunRemaining, b.stunRemaining, t);
    if (b.empRemaining <= a.empRemaining) s.empRemaining = lerp(a.empRemaining, b.empRemaining, t);
    if (a.mortarAiming && b.mortarAiming && a.mortarTargetValid && b.mortarTargetValid) {
        s.mortarTargetPos = lerp(a.mortarTargetPos, b.mortarTargetPos, t);
    }
    return s;
}

ViewState lerpView(const ViewState& a, const ViewState& b, float t) {
    ViewState r;
    r.bobPhase = lerp(a.bobPhase, b.bobPhase, t);
    r.bobStrength = lerp(a.bobStrength, b.bobStrength, t);
    r.swayYaw = lerp(a.swayYaw, b.swayYaw, t);
    r.swayPitch = lerp(a.swayPitch, b.swayPitch, t);
    // Impulses (shot, landing) start immediately and decay smoothly.
    r.weaponKick = b.weaponKick > a.weaponKick ? b.weaponKick : lerp(a.weaponKick, b.weaponKick, t);
    r.cameraKick = b.cameraKick > a.cameraKick ? b.cameraKick : lerp(a.cameraKick, b.cameraKick, t);
    r.cameraRoll = lerp(a.cameraRoll, b.cameraRoll, t);
    r.landing = b.landing > a.landing ? b.landing : lerp(a.landing, b.landing, t);
    r.slideRatio = lerp(a.slideRatio, b.slideRatio, t);
    return r;
}

void lerpWeaponPov(WeaponState& ws, const WeaponState& a, const WeaponState& b, float t) {
    ws.reloadRatio = b.reloading && a.reloading
                            ? lerp(a.reloadRatio, b.reloadRatio, t)
                            : b.reloadRatio;
    ws.spreadDeg = lerp(a.spreadDeg, b.spreadDeg, t);
    if (a.reloading && b.reloading && b.reloadTime >= a.reloadTime) {
        ws.reloadTime = lerp(a.reloadTime, b.reloadTime, t);
    }
    ws.bipodRatio = lerp(a.bipodRatio, b.bipodRatio, t);
    if (a.weaponClass == b.weaponClass) ws.pumpRatio = lerp(a.pumpRatio, b.pumpRatio, t);
    if (a.laserOn && b.laserOn && length(b.laserEnd - a.laserEnd) < 3.0f) {
        ws.laserEnd = lerp(a.laserEnd, b.laserEnd, t);
    }
    ws.muzzleFlash = b.muzzleFlash > a.muzzleFlash
                         ? b.muzzleFlash
                         : lerp(a.muzzleFlash, b.muzzleFlash, t);
    ws.muzzleFlashLeft = b.muzzleFlashLeft > a.muzzleFlashLeft
                             ? b.muzzleFlashLeft
                             : lerp(a.muzzleFlashLeft, b.muzzleFlashLeft, t);
}

} // namespace

GameState lerp(const GameState& a, const GameState& b, float t) {
    if (t >= 1.0f) return b;
    if (t <= 0.0f) return a;

    GameState s = b;
    s.player = lerpPlayer(a.player, b.player, t);
    s.view = lerpView(a.view, b.view, t);
    lerpWeaponPov(s.weapon, a.weapon, b.weapon, t);

    const std::size_t count = std::min(a.soldiers.size(), b.soldiers.size());
    for (std::size_t i = 0; i < count; ++i) {
        const SoldierState& sa = a.soldiers[i];
        const SoldierState& sb = b.soldiers[i];
        SoldierState& st = s.soldiers[i];
        if (sa.alive && sb.alive && length(sb.figure.pos - sa.figure.pos) < 3.0f) {
            st.figure = lerp(sa.figure, sb.figure, t);
            st.throwRatio = sb.throwRatio > sa.throwRatio ? sb.throwRatio : lerp(sa.throwRatio, sb.throwRatio, t);
            st.shieldOpen = lerp(sa.shieldOpen, sb.shieldOpen, t);
            st.move = lerp(sa.move, sb.move, t);
            st.katanaFraction = sb.katanaFraction >= sa.katanaFraction ? lerp(sa.katanaFraction, sb.katanaFraction, t) : sb.katanaFraction;
            st.teleportEffect = sb.teleportEffect > sa.teleportEffect ? sb.teleportEffect : lerp(sa.teleportEffect, sb.teleportEffect, t);
            st.helmetHpFraction = (sb.helmet && sa.helmet) ? lerp(sa.helmetHpFraction, sb.helmetHpFraction, t) : sb.helmetHpFraction;
            if (sa.type == sb.type && std::fabs(sb.maxHealth - sa.maxHealth) < 1.0f) {
                st.health = lerp(sa.health, sb.health, t);
            }
        } else if (sa.corpse && sb.corpse && !sa.alive && !sb.alive) {
            for (std::size_t k = 0; k < st.parts.size(); ++k) st.parts[k] = lerp(sa.parts[k], sb.parts[k], t);
            st.corpseAge = lerp(sa.corpseAge, sb.corpseAge, t);
        }
        st.hitFlash = sb.hitFlash > sa.hitFlash ? sb.hitFlash : lerp(sa.hitFlash, sb.hitFlash, t);
        if (sb.reactAge >= sa.reactAge) st.reactAge = lerp(sa.reactAge, sb.reactAge, t);
    }

    // Fallen corpses: match by ragdoll handle (list may shift).
    for (Corpse& c : s.corpses) {
        for (const Corpse& ca : a.corpses) {
            if (ca.id != c.id) continue;
            for (std::size_t j = 0; j < c.parts.size(); ++j) c.parts[j] = lerp(ca.parts[j], c.parts[j], t);
            c.age = lerp(ca.age, c.age, t);
            break;
        }
    }

    if (a.hud.xp.size() == b.hud.xp.size()) {
        for (std::size_t i = 0; i < s.hud.xp.size(); ++i) {
            s.hud.xp[i].age = lerp(a.hud.xp[i].age, b.hud.xp[i].age, t);
        }
    }
    if (a.hud.killFeed.size() == b.hud.killFeed.size()) {
        for (std::size_t i = 0; i < s.hud.killFeed.size(); ++i) {
            s.hud.killFeed[i].age = lerp(a.hud.killFeed[i].age, b.hud.killFeed[i].age, t);
        }
    }
    if (a.hud.awards.size() == b.hud.awards.size()) {
        for (std::size_t i = 0; i < s.hud.awards.size(); ++i) {
            s.hud.awards[i].age = lerp(a.hud.awards[i].age, b.hud.awards[i].age, t);
        }
    }
    if (a.hud.damage.size() == b.hud.damage.size()) {
        for (std::size_t i = 0; i < s.hud.damage.size(); ++i) {
            s.hud.damage[i].age = lerp(a.hud.damage[i].age, b.hud.damage[i].age, t);
        }
    }
    if (a.hud.numbers.size() == b.hud.numbers.size()) {
        for (std::size_t i = 0; i < s.hud.numbers.size(); ++i) {
            if (b.hud.numbers[i].age >= a.hud.numbers[i].age) {
                s.hud.numbers[i].age = lerp(a.hud.numbers[i].age, b.hud.numbers[i].age, t);
            }
        }
    }
    if (a.grenades.size() == b.grenades.size()) {
        for (std::size_t i = 0; i < s.grenades.size(); ++i) {
            s.grenades[i].pos = lerp(a.grenades[i].pos, b.grenades[i].pos, t);
        }
    }
    if (a.tracers.size() == b.tracers.size()) {
        for (std::size_t i = 0; i < s.tracers.size(); ++i) {
            if (b.tracers[i].age >= a.tracers[i].age) {
                s.tracers[i].age = lerp(a.tracers[i].age, b.tracers[i].age, t);
            }
        }
    }
    if (a.loot.size() == b.loot.size()) {
        for (std::size_t i = 0; i < s.loot.size(); ++i) {
            if (b.loot[i].age >= a.loot[i].age) {
                s.loot[i].age = lerp(a.loot[i].age, b.loot[i].age, t);
            }
        }
    }
    if (a.explosions.size() == b.explosions.size()) {
        for (std::size_t i = 0; i < s.explosions.size(); ++i) {
            s.explosions[i].age = lerp(a.explosions[i].age, b.explosions[i].age, t);
        }
    }
    if (a.helmets.size() == b.helmets.size()) {
        for (std::size_t i = 0; i < s.helmets.size(); ++i) {
            s.helmets[i].pos = lerp(a.helmets[i].pos, b.helmets[i].pos, t);
            s.helmets[i].rot = lerp(a.helmets[i].rot, b.helmets[i].rot, t);
        }
    }
    if (a.smoke.size() == b.smoke.size()) {
        for (std::size_t i = 0; i < s.smoke.size(); ++i) s.smoke[i].age = lerp(a.smoke[i].age, b.smoke[i].age, t);
    }
    if (a.vex.active && b.vex.active) {
        s.vex.health = lerp(a.vex.health, b.vex.health, t);
        s.vex.shield = lerp(a.vex.shield, b.vex.shield, t);
        if (b.vex.napalmRem <= a.vex.napalmRem) s.vex.napalmRem = lerp(a.vex.napalmRem, b.vex.napalmRem, t);
    }
    for (SentryState& sb : s.sentries) {
        for (const SentryState& sa : a.sentries) {
            if (sa.id != sb.id) continue;
            sb.yaw = sa.yaw + angleDiff(sa.yaw, sb.yaw) * t;
            sb.pitch = lerp(sa.pitch, sb.pitch, t);
            sb.deployFraction = lerp(sa.deployFraction, sb.deployFraction, t);
            sb.hitFlash = sb.hitFlash > sa.hitFlash ? sb.hitFlash : lerp(sa.hitFlash, sb.hitFlash, t);
            sb.muzzleFlash = sb.muzzleFlash > sa.muzzleFlash ? sb.muzzleFlash : lerp(sa.muzzleFlash, sb.muzzleFlash, t);
            if (sa.laserOn && sb.laserOn && length(sb.laserEnd - sa.laserEnd) < 4.0f) {
                sb.laserEnd = lerp(sa.laserEnd, sb.laserEnd, t);
            }
            break;
        }
    }
    for (PlayerSentry& sb : s.fieldKs.turret.sentries) {
        for (const PlayerSentry& sa : a.fieldKs.turret.sentries) {
            if (sa.id != sb.id) continue;
            sb.yaw = sa.yaw + angleDiff(sa.yaw, sb.yaw) * t;
            sb.pitch = lerp(sa.pitch, sb.pitch, t);
            sb.deployFraction = lerp(sa.deployFraction, sb.deployFraction, t);
            sb.muzzleFlash = sb.muzzleFlash > sa.muzzleFlash ? sb.muzzleFlash : lerp(sa.muzzleFlash, sb.muzzleFlash, t);
            if (sb.remaining <= sa.remaining) sb.remaining = lerp(sa.remaining, sb.remaining, t);
            break;
        }
    }
    for (MortarTarget& mb : s.mortarTargets) {
        for (const MortarTarget& ma : a.mortarTargets) {
            if (ma.owner == mb.owner && length(mb.pos - ma.pos) < 0.05f && mb.remaining <= ma.remaining) {
                mb.remaining = lerp(ma.remaining, mb.remaining, t);
                break;
            }
        }
    }
    if (a.hud.detected.size() == b.hud.detected.size()) {
        for (std::size_t i = 0; i < s.hud.detected.size(); ++i) {
            s.hud.detected[i].age = lerp(a.hud.detected[i].age, b.hud.detected[i].age, t);
        }
    }
    s.hud.flashblind = lerp(a.hud.flashblind, b.hud.flashblind, t);
    s.player.plateRatio = lerp(a.player.plateRatio, b.player.plateRatio, t);
    s.player.knifeRatio = b.player.knifeRatio > a.player.knifeRatio
                                 ? lerp(a.player.knifeRatio, b.player.knifeRatio, t)
                                 : b.player.knifeRatio;
    s.player.throwRatio = lerp(a.player.throwRatio, b.player.throwRatio, t);
    if (b.hud.hitmarker <= a.hud.hitmarker) {
        s.hud.hitmarker = lerp(a.hud.hitmarker, b.hud.hitmarker, t);
    }
    if (b.hud.damageFlash <= a.hud.damageFlash) {
        s.hud.damageFlash = lerp(a.hud.damageFlash, b.hud.damageFlash, t);
    }
    for (TeammateState& mb : s.teammates) {
        for (const TeammateState& ma : a.teammates) {
            if (ma.slot != mb.slot) continue;
            if (length(mb.pos - ma.pos) < 4.0f) mb.pos = lerp(ma.pos, mb.pos, t);
            mb.vel = lerp(ma.vel, mb.vel, t);
            mb.yaw = ma.yaw + std::remainder(mb.yaw - ma.yaw, 2.0f * PI) * t;
            mb.pitch = lerp(ma.pitch, mb.pitch, t);
            mb.crouchRatio = lerp(ma.crouchRatio, mb.crouchRatio, t);
            mb.sprintRatio = lerp(ma.sprintRatio, mb.sprintRatio, t);
            mb.adsRatio = lerp(ma.adsRatio, mb.adsRatio, t);
            mb.stepPhase = lerp(ma.stepPhase, mb.stepPhase, t);
            mb.health = lerp(ma.health, mb.health, t);
            mb.reviveProgress = lerp(ma.reviveProgress, mb.reviveProgress, t);
            mb.muzzleFlash = mb.muzzleFlash > ma.muzzleFlash
                                 ? mb.muzzleFlash
                                 : lerp(ma.muzzleFlash, mb.muzzleFlash, t);
            mb.muzzleFlashLeft = mb.muzzleFlashLeft > ma.muzzleFlashLeft
                                     ? mb.muzzleFlashLeft
                                     : lerp(ma.muzzleFlashLeft, mb.muzzleFlashLeft, t);
            mb.reloadRatio = (ma.reloading && mb.reloading && ma.activeWeaponKind == mb.activeWeaponKind &&
                              mb.reloadRatio >= ma.reloadRatio)
                                 ? lerp(ma.reloadRatio, mb.reloadRatio, t)
                                 : mb.reloadRatio;
            break;
        }
    }
    if (a.spectator.active && b.spectator.active && a.spectator.slot == b.spectator.slot) {
        s.spectator.player = lerpPlayer(a.spectator.player, b.spectator.player, t);
        s.spectator.player.yaw = a.spectator.player.yaw +
                                 std::remainder(b.spectator.player.yaw - a.spectator.player.yaw, 2.0f * PI) * t;
        s.spectator.player.plateRatio = lerp(a.spectator.player.plateRatio, b.spectator.player.plateRatio, t);
        s.spectator.player.knifeRatio =
            b.spectator.player.knifeRatio > a.spectator.player.knifeRatio
                ? lerp(a.spectator.player.knifeRatio, b.spectator.player.knifeRatio, t)
                : b.spectator.player.knifeRatio;
        s.spectator.player.throwRatio = lerp(a.spectator.player.throwRatio, b.spectator.player.throwRatio, t);
        s.spectator.player.grenadeCook = lerp(a.spectator.player.grenadeCook, b.spectator.player.grenadeCook, t);
        s.spectator.player.revivingRatio = lerp(a.spectator.player.revivingRatio, b.spectator.player.revivingRatio, t);
        s.spectator.player.reviveProgress =
            lerp(a.spectator.player.reviveProgress, b.spectator.player.reviveProgress, t);
        s.spectator.view = lerpView(a.spectator.view, b.spectator.view, t);
        lerpWeaponPov(s.spectator.weapon, a.spectator.weapon, b.spectator.weapon, t);
        if (s.spectator.activeWeapon >= 0 && s.spectator.activeWeapon < STATE_WEAPON_SLOTS) {
            s.spectator.weaponSlots[static_cast<std::size_t>(s.spectator.activeWeapon)] = s.spectator.weapon;
        }
    }
    if (a.pvp.active && b.pvp.active && a.pvp.phase == b.pvp.phase && a.pvp.round == b.pvp.round) {
        s.pvp.timer = lerp(a.pvp.timer, b.pvp.timer, t);
        if (a.pvp.captureHolder == b.pvp.captureHolder) {
            s.pvp.captureProgress = lerp(a.pvp.captureProgress, b.pvp.captureProgress, t);
        }
        if (b.pvp.enemyShotBlipTimer <= a.pvp.enemyShotBlipTimer) {
            s.pvp.enemyShotBlipTimer = lerp(a.pvp.enemyShotBlipTimer, b.pvp.enemyShotBlipTimer, t);
        }
    }
    if (a.overdrive.evacVoteActive && b.overdrive.evacVoteActive &&
        b.overdrive.evacVoteRemaining <= a.overdrive.evacVoteRemaining) {
        s.overdrive.evacVoteRemaining = lerp(a.overdrive.evacVoteRemaining, b.overdrive.evacVoteRemaining, t);
    }
    if (a.overdrive.evacActive && b.overdrive.evacActive &&
        b.overdrive.evacRemaining <= a.overdrive.evacRemaining) {
        s.overdrive.evacRemaining = lerp(a.overdrive.evacRemaining, b.overdrive.evacRemaining, t);
    }
    if (a.overdrive.midWaveEvent != MidWaveEvent::None && a.overdrive.midWaveEvent == b.overdrive.midWaveEvent &&
        b.overdrive.midWaveRemaining <= a.overdrive.midWaveRemaining) {
        s.overdrive.midWaveRemaining = lerp(a.overdrive.midWaveRemaining, b.overdrive.midWaveRemaining, t);
    }
    if (a.overdrive.crateActive && b.overdrive.crateActive && a.overdrive.crateOpening && b.overdrive.crateOpening &&
        b.overdrive.crateRouletteRemaining <= a.overdrive.crateRouletteRemaining) {
        s.overdrive.crateRouletteRemaining =
            lerp(a.overdrive.crateRouletteRemaining, b.overdrive.crateRouletteRemaining, t);
    }
    if (a.overdrive.duelActive && b.overdrive.duelActive && b.overdrive.duelRemaining <= a.overdrive.duelRemaining) {
        s.overdrive.duelRemaining = lerp(a.overdrive.duelRemaining, b.overdrive.duelRemaining, t);
    }
    if (a.player.overdrive.promptKind == b.player.overdrive.promptKind &&
        a.player.overdrive.promptKind != OverdrivePromptKind::None &&
        b.player.overdrive.promptRemaining <= a.player.overdrive.promptRemaining) {
        s.player.overdrive.promptRemaining =
            lerp(a.player.overdrive.promptRemaining, b.player.overdrive.promptRemaining, t);
    }
    if (a.player.overdrive.tempWeapon != OverdriveTempWeapon::None &&
        a.player.overdrive.tempWeapon == b.player.overdrive.tempWeapon &&
        b.player.overdrive.tempWeaponRemaining <= a.player.overdrive.tempWeaponRemaining) {
        s.player.overdrive.tempWeaponRemaining =
            lerp(a.player.overdrive.tempWeaponRemaining, b.player.overdrive.tempWeaponRemaining, t);
    }
    if (b.player.overdrive.godModeRemaining <= a.player.overdrive.godModeRemaining) {
        s.player.overdrive.godModeRemaining =
            lerp(a.player.overdrive.godModeRemaining, b.player.overdrive.godModeRemaining, t);
    }
    if (b.player.overdrive.hudDisruptRemaining <= a.player.overdrive.hudDisruptRemaining) {
        s.player.overdrive.hudDisruptRemaining =
            lerp(a.player.overdrive.hudDisruptRemaining, b.player.overdrive.hudDisruptRemaining, t);
    }
    if (b.player.overdrive.aggroMagnetRemaining <= a.player.overdrive.aggroMagnetRemaining) {
        s.player.overdrive.aggroMagnetRemaining =
            lerp(a.player.overdrive.aggroMagnetRemaining, b.player.overdrive.aggroMagnetRemaining, t);
    }
    // Smooth wave clock & Fortress turrets/bases between 60 Hz ticks so high-refresh monitors (144-330 Hz)
    // never show 60 Hz stair-stepping on enemy motion clocks or turret barrels.
    if (b.waves.time >= a.waves.time) {
        s.waves.time = lerp(a.waves.time, b.waves.time, t);
    }
    if (a.waves.phase == b.waves.phase && b.waves.remaining <= a.waves.remaining) {
        s.waves.remaining = lerp(a.waves.remaining, b.waves.remaining, t);
    }
    if (b.waves.sinceWaveStart >= a.waves.sinceWaveStart) {
        s.waves.sinceWaveStart = lerp(a.waves.sinceWaveStart, b.waves.sinceWaveStart, t);
    }
    if (a.fortress.mainBaseHpMax > 0.0f && b.fortress.mainBaseHpMax > 0.0f) {
        s.fortress.mainBaseHp = lerp(a.fortress.mainBaseHp, b.fortress.mainBaseHp, t);
    }
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        if (a.fortress.baseHpMax[idx] > 0.0f && b.fortress.baseHpMax[idx] > 0.0f) {
            s.fortress.baseHp[idx] = lerp(a.fortress.baseHp[idx], b.fortress.baseHp[idx], t);
        }
    }
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        const FortressPadState& pa = a.fortress.pads[idx];
        const FortressPadState& pb = b.fortress.pads[idx];
        FortressPadState& ps = s.fortress.pads[idx];
        if (pa.active() && pb.active() && pa.kind == pb.kind) {
            ps.yaw = pa.yaw + angleDiff(pa.yaw, pb.yaw) * t;
            ps.pitch = lerp(pa.pitch, pb.pitch, t);
            ps.hp = lerp(pa.hp, pb.hp, t);
        } else if (!pa.active() && !pb.active() && pb.rebuildCooldown <= pa.rebuildCooldown) {
            ps.rebuildCooldown = lerp(pa.rebuildCooldown, pb.rebuildCooldown, t);
        }
    }
    // Smooth interpolation for active Friendly K9 killstreak dogs (matched by stable id).
    for (FriendlyK9& db : s.fieldKs.k9.dogs) {
        for (const FriendlyK9& da : a.fieldKs.k9.dogs) {
            if (da.id != db.id) continue;
            if (length(db.pos - da.pos) < 4.0f) db.pos = lerp(da.pos, db.pos, t);
            db.yaw = da.yaw + std::remainder(db.yaw - da.yaw, 2.0f * PI) * t;
            db.walkPhase = da.walkPhase + std::remainder(db.walkPhase - da.walkPhase, 2.0f * PI) * t;
            db.stride = lerp(da.stride, db.stride, t);
            db.biteRatio = db.biteRatio > da.biteRatio ? db.biteRatio : lerp(da.biteRatio, db.biteRatio, t);
            db.hitFlash = db.hitFlash > da.hitFlash ? db.hitFlash : lerp(da.hitFlash, db.hitFlash, t);
            if (db.remaining <= da.remaining) db.remaining = lerp(da.remaining, db.remaining, t);
            break;
        }
    }
    return s;
}

} // namespace milly
