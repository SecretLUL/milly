// Enemy AI in wave mode (M3, PLAN.md section 6 and "Wave mode specifications"):
//   - Search: enemies only know roughly the area where the player is.
//   - Sight: view cone and sight range; detection takes longer with distance,
//     crouching and standing still, shorter with laser. Smoke and flashbangs prevent it.
//   - Hearing: gunshots (silencer: small hearing range), footsteps, explosions.
//   - Combat: soldiers run to cover and alternate peeking/shooting, some flank,
//     and anyone hiding too long gets a grenade. Rushers sprint at the player.
//     Armored units advance slowly and fire long bursts.
//   - Specialists (Juggernaut, Infiltrator, Grenadier, Sniper, Bomber, Shieldbearer,
//     Pyromaniac, Phantom, Technician) are in core/game_enemies_specialists.cpp.
//   - Fairness: reaction time, hit chance instead of perfect aim.
#include "core/game.h"

#include "core/game_enemies_internal.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace game_helpers;
using namespace enemy_internal;

namespace {

constexpr float COVER_OFFSET = 0.65f; // how far in front of the obstacle face the enemy stands
constexpr float COVER_GRID = 1.6f;    // spacing of cover points along a face
constexpr float PEEK_SIDE = 0.95f;    // how far beside tall cover the enemy steps out to shoot

} // namespace

// ---------------------------------------------------------------------------
// Cover points: computed once on load from the map's boxes
// ---------------------------------------------------------------------------

void Game::computeCovers() {
    covers_.clear();
    if (!nav_.ready()) return;
    for (const Block& block : map_.blocks) {
        if (block.kind == BlockKind::Floor || block.kind == BlockKind::Railing || block.kind == BlockKind::Marker) continue;
        if (block.pitch != 0.0f) continue; // ramps are not cover
        const Mat4 pose = block.transform();
        const float bottom = block.center.y - 0.5f * block.size.y;
        const float top = block.center.y + 0.5f * block.size.y;
        // The four vertical faces: normal and direction along the face (in box coordinates).
        const Vec3 normals[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
        for (const Vec3& nl : normals) {
            const float halfNormal = nl.x != 0.0f ? 0.5f * block.size.x : 0.5f * block.size.z;
            const float halfLen = nl.x != 0.0f ? 0.5f * block.size.z : 0.5f * block.size.x;
            const Vec3 alongLocal = nl.x != 0.0f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
            const Vec3 outward = normalized(transformDirection(pose, nl));
            const Vec3 along = normalized(transformDirection(pose, alongLocal));
            const int count = std::max(1, static_cast<int>((2.0f * halfLen - 0.6f) / COVER_GRID) + 1);
            for (int k = 0; k < count; ++k) {
                const float t = count == 1 ? 0.0f
                                           : -halfLen + 0.3f + (2.0f * halfLen - 0.6f) * static_cast<float>(k) /
                                                                   static_cast<float>(count - 1);
                const Vec3 local = nl * halfNormal + alongLocal * t;
                // Point in front of the face, at the height of the floor the box rests on.
                Vec3 point = transformPoint(pose, local) + outward * COVER_OFFSET;
                point.y = bottom + 0.2f;
                const auto ground = nav_.nearestPoint(point, 0.35f);
                if (!ground) continue;
                if (std::fabs(ground->y - bottom) > 0.7f) continue; // not on the same floor as this box
                const float height = top - ground->y;
                if (height < 0.9f) continue; // too low to take cover behind
                bool duplicate = false;
                for (const Cover& c : covers_) {
                    if (length(c.pos - *ground) < 0.9f) {
                        duplicate = true;
                        break;
                    }
                }
                if (duplicate) continue;
                Cover c;
                c.pos = *ground;
                c.outward = normalized(horizontal(outward));
                c.along = normalized(horizontal(along));
                c.tall = height >= 1.65f;
                covers_.push_back(c);
            }
        }
    }
}

// Elevated, reachable-on-foot sniper positions outside buildings (e.g. pipe bridge, container stacks,
// loading ramp, or raised platforms with stairs/ramps). Deterministically computed once on load.
void Game::computeSniperPoints() {
    sniperVantages_.clear();
    if (!nav_.ready()) return;
    const bool startOutside = !inBuilding(map_.playerSpawn);
    constexpr float MARGIN = 0.5f;
    constexpr float GRID = 2.5f;
    for (const Block& block : map_.blocks) {
        if (block.kind == BlockKind::Floor || block.kind == BlockKind::Railing || block.kind == BlockKind::Marker ||
            block.kind == BlockKind::Ramp) {
            continue;
        }
        if (block.pitch != 0.0f) continue;
        const float top = block.center.y + 0.5f * block.size.y;
        if (top < 0.85f || block.size.x < 0.9f || block.size.z < 0.9f) continue;
        const Mat4 pose = block.transform();
        const float halfX = std::max(0.0f, 0.5f * block.size.x - MARGIN);
        const float halfZ = std::max(0.0f, 0.5f * block.size.z - MARGIN);
        const int nx = halfX > 0.25f ? std::max(1, static_cast<int>(std::floor(2.0f * halfX / GRID)) + 1) : 1;
        const int nz = halfZ > 0.25f ? std::max(1, static_cast<int>(std::floor(2.0f * halfZ / GRID)) + 1) : 1;
        for (int ix = 0; ix < nx; ++ix) {
            const float lx = nx == 1 ? 0.0f : -halfX + 2.0f * halfX * static_cast<float>(ix) / static_cast<float>(nx - 1);
            for (int iz = 0; iz < nz; ++iz) {
                const float lz = nz == 1 ? 0.0f : -halfZ + 2.0f * halfZ * static_cast<float>(iz) / static_cast<float>(nz - 1);
                Vec3 p = transformPoint(pose, {lx, 0.5f * block.size.y, lz});
                p.y = top + 0.1f;
                const auto ground = nav_.nearestPoint(p, 0.55f);
                if (!ground) continue;
                if (std::fabs(ground->y - top) > 0.35f || ground->y < 0.85f) continue;
                if (inSpawn(*ground) || inBuildingWithMargin(*ground, 1.0f)) continue;
                if (startOutside && nav_.findPath(map_.playerSpawn, *ground, true).empty()) continue;
                bool duplicate = false;
                for (const Vec3& q : sniperVantages_) {
                    if (horizontalDistance(q, *ground) < 2.2f && std::fabs(q.y - ground->y) < 0.6f) {
                        duplicate = true;
                        break;
                    }
                }
                if (!duplicate) sniperVantages_.push_back(*ground);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Sight and hearing
// ---------------------------------------------------------------------------

Vec3 Game::enemyEye(std::size_t index) const {
    const Figure& f = s_.soldiers[index].figure;
    if (f.quadruped) {
        const float scale = std::clamp(f.scale, 0.25f, 4.0f);
        return f.pos + Vec3{0.0f, 0.62f * scale, 0.0f};
    }
    const float baseScale = f.bulk > 1.0f ? std::clamp(f.bulk, 1.0f, VEX_SCALE_MAX) : 1.0f;
    const float scale = baseScale * std::clamp(f.scale, 0.25f, 4.0f);
    const float standing = (SOLDIER_EYE_HEIGHT + 0.22f * std::clamp(f.bulk, 0.0f, 1.0f)) * scale;
    return f.pos + Vec3{0.0f, lerp(standing, ENEMY_EYE_CROUCHED * scale, std::clamp(f.crouch, 0.0f, 1.0f)), 0.0f};
}

bool Game::lineOfSightClear(Vec3 from, Vec3 to) const {
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 0.01f) return true;
    const RayHit wall = physics_.raycast(from, d * (1.0f / l), l);
    if (wall.hit && wall.distance < l - 0.15f) return false;
    return !smokeBetween(from, to);
}

bool Game::enemySeesPlayer(std::size_t index, float* distance) const {
    const PlayerState& p = s_.player;
    const SoldierState& g = s_.soldiers[index];
    const SoldierInternal& intern = soldiers_[index];
    const SoldierValues& sv = values_->soldier;
    const Vec3 e = enemyEye(index);
    *distance = length(eye() - e);
    if (p.dead || p.downed || p.bledOut || (g.blinded > 0.0f && intern.flashlightTime <= 0.0f)) return false;
    if (coopActive_ && activePlayer_ >= 0 && !isPlayerTargetable(activePlayer_)) return false;
    if (*distance > enemySightRange(g.type)) return false; // Sniper sees much farther
    // View cone. Anyone who already knows the player or was hit looks around.
    float half = 0.5f * degToRad(sv.sightAngle);
    if (s_.weapon.laserOn) half = std::max(half, 0.5f * degToRad(values_->perception.laserViewAngle));
    const bool allAround = intern.ai == Ai::Combat || intern.alert > 0.0f || *distance < sv.closeRange;
    if (!allAround && std::fabs(angleDiff(g.figure.yaw, yawTo(g.figure.pos, p.pos))) > half) return false;
    // Chest or head clearly visible?
    const Vec3 chest = p.pos + Vec3{0.0f, p.eyeHeight * 0.6f, 0.0f};
    return lineOfSightClear(e, chest) || lineOfSightClear(e, eye());
}

void Game::sound(Vec3 pos, float range, bool gunshot) {
    if (!map_.waves || range <= 0.0f) return;
    // Co-op: shots and noises from a downed/dead player (e.g. Last Stand pistol)
    // do not pull enemies back onto the body while at least one teammate is standing.
    if (coopActive_ && activePlayer_ >= 0 && !isPlayerTargetable(activePlayer_)) {
        const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
        if (state.hasStanding()) return;
    }
    sounds_.push_back({pos, range, gunshot, activePlayer_});
}

void Game::hearSounds() {
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);

    // Co-op: as soon as a player is downed and at least one teammate is standing,
    // immediately clear aggro, waypoints, covers, and sniper positions around the downed player
    // and actively redirect enemies to a standing teammate (prevents body camping).
    if (coopActive_ && state.hasStanding()) {
        for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
            const SoldierState& g = s_.soldiers[i];
            SoldierInternal& intern = soldiers_[i];
            if (!g.alive || intern.free) continue;

            if (!isPlayerTargetable(intern.targetPlayer)) {
                const int newTarget = chooseEnemyTargetCoop(i);
                if (newTarget >= 0) {
                    const Vec3 standPos = slots_[static_cast<std::size_t>(newTarget)].player.pos;
                    intern.targetPlayer = newTarget;
                    if (intern.cover >= 0) {
                        covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
                        intern.cover = -1;
                    }
                    intern.sees = false;
                    intern.cornerHoldRem = 0.0f;
                    intern.sinceDirectSight = 999.0f;
                    intern.noLineOfFire = 0.0f;
                    intern.aimTimer = 0.0f;
                    intern.knifeTimer = -1.0f;
                    intern.hasVantage = false;
                    intern.vantagePath.clear();
                    intern.retreating = false;
                    if (g.type == EnemyType::Bomber && intern.fuseTimer >= 0.0f &&
                        !state.standingNear(g.figure.pos, values_->bomber.detonateDistance + 2.5f, 2.5f)) {
                        intern.fuseTimer = -1.0f;
                    }
                    intern.lastPos = standPos;
                    intern.lastPos = standPos;
                    intern.searchCenter = standPos;
                    intern.withoutSight = 0.0f;
                    intern.ai = Ai::Investigate;
                    intern.investigateRem = values_->behavior.searchAfterContact;
                    intern.detection = std::max(intern.detection, 0.99f);
                    intern.aiTimer = 0.0f;
                    if (g.type != EnemyType::Sniper && !enemiesStandStill_) {
                        const int downedIdx = state.hasIsolated()
                                                  ? state.nearIsolatedDowned(g.figure.pos, DOWNED_ANTI_CAMP_RADIUS)
                                                  : -1;
                        if (downedIdx >= 0 && !state.standingNear(g.figure.pos, DOWNED_COMBAT_NEAR)) {
                            const float minStand =
                                g.type == EnemyType::Grenadier ? values_->grenadier.rangeMin + 2.0f : 0.0f;
                            if (const auto evade = findEvadeTargetFromDowned(
                                    nav_, state, g.figure.pos, standPos,
                                    state.isolatedDowned[static_cast<std::size_t>(downedIdx)], false, minStand,
                                    map_.buildings, map_.entrances, rng_, i)) {
                                setMoveTarget(i, *evade, true);
                            } else {
                                moveToContact(i, standPos, true);
                            }
                        } else {
                            moveToContact(i, standPos, true);
                        }
                    }
                }
                continue;
            }

            if (!state.hasIsolated()) continue;
            const Vec3 standPos = slots_[static_cast<std::size_t>(intern.targetPlayer)].player.pos;
            if (g.type == EnemyType::Bomber && intern.fuseTimer >= 0.0f &&
                !state.standingNear(g.figure.pos, values_->bomber.detonateDistance + 2.5f, 2.5f)) {
                intern.fuseTimer = -1.0f;
            }
            if (intern.cover >= 0 &&
                state.nearIsolatedDowned(covers_[static_cast<std::size_t>(intern.cover)].pos, DOWNED_STOP_MIN) >= 0) {
                covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
                intern.cover = -1;
                intern.aiTimer = 0.0f;
            }
            if (g.type == EnemyType::Sniper && intern.hasVantage &&
                state.nearIsolatedDowned(intern.vantage, DOWNED_COVER_MIN) >= 0) {
                intern.hasVantage = false;
                intern.vantagePath.clear();
                intern.aiTimer = 0.0f;
            }
            const int lastDowned = state.nearIsolatedDowned(intern.lastPos, DOWNED_AVOID_RADIUS);
            if (lastDowned >= 0 &&
                horizontalDistance(standPos, state.isolatedDowned[static_cast<std::size_t>(lastDowned)]) >
                    DOWNED_AVOID_RADIUS) {
                intern.lastPos = standPos;
                intern.lastPos = standPos;
                if (intern.ai == Ai::Combat && !intern.sees) {
                    intern.ai = Ai::Investigate;
                    intern.investigateRem = values_->behavior.searchAfterContact;
                    intern.withoutSight = 0.0f;
                }
                intern.aiTimer = 0.0f;
                if (g.type != EnemyType::Sniper && !enemiesStandStill_) {
                    moveToContact(i, standPos, true);
                }
            }
            if (state.nearIsolatedDowned(intern.searchCenter, DOWNED_AVOID_RADIUS) >= 0) {
                intern.searchCenter = standPos;
            }
        }
    }

    for (const Sound& nz : sounds_) {
        if (coopActive_ && state.hasStanding()) {
            // Ignore noises (including Last Stand pistol) from downed/dead players.
            if (nz.player >= 0 && !isPlayerTargetable(nz.player)) continue;
            // World explosions right next to an isolated downed player do not pull bots to the body.
            if (nz.player < 0 && state.nearIsolatedDowned(nz.pos, DOWNED_AVOID_RADIUS) >= 0) continue;
        }
        for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
            const SoldierState& g = s_.soldiers[i];
            SoldierInternal& intern = soldiers_[i];
            if (!g.alive || intern.free) continue;
            const float d = length(g.figure.pos - nz.pos);
            if (d > nz.range) continue;
            if (nz.gunshot) {
                // A gunshot gives away the shooter: the enemy now knows where the player is.
                if (coopActive_) {
                    if (nz.player >= 0 && isPlayerTargetable(nz.player)) {
                        intern.targetPlayer = nz.player;
                    } else if (state.hasStanding()) {
                        continue;
                    }
                }
                if (intern.ai == Ai::Combat) {
                    if (!intern.sees) intern.lastPos = nz.pos;
                } else {
                    startCombat(i, false);
                    intern.lastPos = nz.pos;
                }
                continue;
            }
            if (intern.ai == Ai::Combat) continue;
            // Footsteps and explosions: enemy goes to investigate, but only knows roughly where.
            const float err = std::min(0.15f * d, 4.0f);
            Vec3 checkPos = nz.pos + Vec3{rng_.range(-err, err), 0.0f, rng_.range(-err, err)};
            if (coopActive_ && state.hasIsolated() && state.nearIsolatedDowned(checkPos, DOWNED_AVOID_RADIUS) >= 0) {
                if (state.nearIsolatedDowned(nz.pos, DOWNED_AVOID_RADIUS) >= 0) continue;
                checkPos = nz.pos;
            }
            intern.lastPos = checkPos;
            intern.ai = Ai::Investigate;
            intern.investigateRem = values_->behavior.searchAfterContact;
            intern.aiTimer = 1.0f;
            moveToContact(i, intern.lastPos, d < 20.0f);
        }
    }
}

// The enemy now knows where the player is. seen: spotted directly
// (which triggers the yellow edge indicator on screen).
void Game::startCombat(std::size_t index, bool seen) {
    if (!map_.waves) return;
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (!g.alive) return;

    Vec3 targetPos = s_.player.pos;
    int targetSlot = activePlayer_;
    if (coopActive_) {
        if (seen) {
            if (activePlayer_ < 0 || !isPlayerTargetable(activePlayer_)) return;
            targetSlot = activePlayer_;
            targetPos = s_.player.pos;
            intern.targetPlayer = targetSlot;
        } else if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
            if (!isPlayerTargetable(activePlayer_)) {
                // Hit from a downed player (Last Stand pistol):
                // never pull aggro back onto the downed player! Standing teammates always have priority.
                const int stand = chooseEnemyTargetCoop(index);
                if (stand < 0) return;
                if (intern.ai == Ai::Combat && isPlayerTargetable(intern.targetPlayer)) return;
                intern.targetPlayer = stand;
                intern.lastPos = slots_[static_cast<std::size_t>(stand)].player.pos;
                intern.ai = Ai::Investigate;
                intern.investigateRem = values_->behavior.searchAfterContact;
                intern.aiTimer = 0.0f;
                moveToContact(index, intern.lastPos, true);
                return;
            }
            targetSlot = activePlayer_;
            targetPos = s_.player.pos;
            intern.targetPlayer = targetSlot;
        } else {
            // Called without an active player context (e.g. from hearSounds): read standing target from slots_.
            const int stand = isPlayerTargetable(intern.targetPlayer) ? intern.targetPlayer : chooseEnemyTargetCoop(index);
            if (stand < 0) return;
            targetSlot = stand;
            targetPos = slots_[static_cast<std::size_t>(stand)].player.pos;
            intern.targetPlayer = targetSlot;
        }
    }

    intern.lastPos = targetPos;
    intern.detection = 1.0f;
    if (intern.ai == Ai::Combat) return;
    intern.ai = Ai::Combat;
    const float reactFactor = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive)
                                  ? values_->waveRisk.aggressiveReactionFactor
                                  : 1.0f;
    intern.reaction = values_->soldier.reactionTime * reactFactor;
    intern.inBurst = 0;
    intern.pause = 0.0f;
    intern.shotTimer = 0.0f;
    intern.aiTimer = 0.0f; // decide immediately (find cover)
    intern.aimTimer = 0.0f;
    intern.withoutSight = seen ? 0.0f : intern.withoutSight;
    if (seen) {
        intern.sinceDirectSight = 0.0f;
        intern.lastPos = targetPos;
        s_.hud.detected.push_back({yawTo(targetPos, g.figure.pos), 0.0f});
        emit(EventKind::Spotted, g.figure.pos);
    }
    // Nearby comrades become alert and come to investigate.
    for (std::size_t k = 0; k < s_.soldiers.size(); ++k) {
        if (k == index || !s_.soldiers[k].alive || soldiers_[k].free) continue;
        SoldierInternal& other = soldiers_[k];
        if (other.ai != Ai::Search) continue;
        if (length(s_.soldiers[k].figure.pos - g.figure.pos) > 20.0f) continue;
        if (coopActive_ && targetSlot >= 0 && isPlayerTargetable(targetSlot)) other.targetPlayer = targetSlot;
        other.ai = Ai::Investigate;
        other.lastPos = targetPos;
        other.investigateRem = values_->behavior.searchAfterContact;
        other.aiTimer = 1.0f;
        moveToContact(k, other.lastPos, true);
    }
}

// Run to the suspected player position (heard noise, comrade spotted them, long without contact).
// The Sniper does not run there (Ammar, 25.11.2026): they immediately re-decide and seek an outdoor
// vantage point at range (thinkSniper).
void Game::moveToContact(std::size_t index, Vec3 pos, bool urgent) {
    if (s_.soldiers[index].type == EnemyType::Sniper) {
        soldiers_[index].aiTimer = 0.0f;
        return;
    }
    setMoveTarget(index, pos, urgent);
}

// ---------------------------------------------------------------------------
// Movement
// ---------------------------------------------------------------------------

bool Game::inSpawn(Vec3 pos) const {
    for (const Vec3& gate : map_.entrances) {
        if (horizontalDistance(pos, gate) < 6.0f) return true;
    }
    return false;
}

Navigation& Game::navFor(EnemyType type) {
    return (type == EnemyType::CommanderVex && navVex_.ready()) ? navVex_ : nav_;
}

const Navigation& Game::navFor(EnemyType type) const {
    return (type == EnemyType::CommanderVex && navVex_.ready()) ? navVex_ : nav_;
}

Navigation& Game::navForSoldier(std::size_t index) {
    return index < s_.soldiers.size() ? navFor(s_.soldiers[index].type) : nav_;
}

const Navigation& Game::navForSoldier(std::size_t index) const {
    return index < s_.soldiers.size() ? navFor(s_.soldiers[index].type) : nav_;
}

std::optional<Vec3> Game::scatterOnMap(bool avoidBuildings, const Navigation* targetNav) {
    const Navigation& n = targetNav ? *targetNav : nav_;
    std::optional<Vec3> fallback;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const auto p = n.randomPointOnMap(rng_, avoidBuildings);
        if (!p) break;
        fallback = p;
        if (!inSpawn(*p)) return p;
    }
    return fallback;
}

void Game::setMoveTarget(std::size_t index, Vec3 target, bool urgent) {
    const SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    float speed = urgent ? values_->soldier.runSpeed : values_->soldier.walkSpeed;
    if (g.type == EnemyType::Rusher) speed = urgent ? values_->rusher.runSpeed : values_->rusher.walkSpeed;
    if (g.type == EnemyType::Armored) speed = values_->armored.walkSpeed;
    if (g.type == EnemyType::Juggernaut) speed = values_->juggernaut.walkSpeed; // never runs
    if (g.type == EnemyType::Infiltrator) speed = urgent ? values_->infiltrator.runSpeed : values_->infiltrator.walkSpeed;
    if (g.type == EnemyType::Grenadier) speed = urgent ? values_->grenadier.runSpeed : values_->grenadier.walkSpeed;
    if (g.type == EnemyType::Sniper) speed = urgent ? values_->sniperEnemy.runSpeed : values_->sniperEnemy.walkSpeed;
    if (g.type == EnemyType::Bomber) speed = urgent ? values_->bomber.runSpeed : values_->bomber.walkSpeed;
    if (g.type == EnemyType::Shieldbearer) speed = values_->shieldbearer.walkSpeed; // advances slowly behind shield
    if (g.type == EnemyType::Pyro) speed = urgent ? values_->pyro.runSpeed : values_->pyro.walkSpeed;
    if (g.type == EnemyType::Phantom) speed = urgent ? values_->phantom.runSpeed : values_->phantom.walkSpeed;
    if (g.type == EnemyType::Technician) speed = urgent ? values_->technician.runSpeed : values_->technician.walkSpeed;
    if (g.type == EnemyType::K9) speed = urgent ? values_->k9.runSpeed : values_->k9.walkSpeed;
    if (g.type == EnemyType::CommanderVex) {
        const std::uint8_t ph = (s_.vex.active && s_.vex.soldierIndex == static_cast<int>(index)) ? s_.vex.phase : 1;
        speed = vexMoveSpeedForPhase(ph);
    } else if (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive) {
        speed *= values_->waveRisk.aggressiveSpeedFactor;
    }
    speed *= ksJamPulseSpeedFactor(index); // Skeleton 29.11.2026 (group "airstrike"): jammer pulse
    speed *= overdriveEnemySpeedFactor(g);
    if (intern.cryoTimer > 0.0f) speed *= std::clamp(values_->cryoGrenade.speedFactor, 0.1f, 1.0f);
    intern.urgent = urgent;
    intern.hasVantage = false; // Sniper: every new move target replaces the position (findSniperVantage sets it again)
    Navigation& n = navForSoldier(index);
    const bool avoidBldgs = g.type == EnemyType::Sniper || g.type == EnemyType::CommanderVex;
    if (enemiesStandStill_ || intern.staggerTimer > 0.0f || (g.blinded > 0.0f && intern.flashlightTime <= 0.0f)) {
        n.stopAgent(intern.agent); // blinded, staggered, or test enemy: stands still
        return;
    }
    n.setSpeed(intern.agent, speed);
    const bool directOk = !(g.type == EnemyType::CommanderVex && inBuilding(target)) && n.setTarget(intern.agent, target);
    if (!directOk && !n.isMoving(intern.agent)) {
        // Commander VEX never enters buildings: if the target is inside a building or on a roof/catwalk,
        // he heads to the nearest free outdoor point on his large navmesh instead.
        if (g.type == EnemyType::CommanderVex) {
            std::optional<Vec3> outside = n.nearestPoint(target, 24.0f, false, true);
            if (!outside) {
                outside = n.nearestPoint({target.x, map_.playerSpawn.y, target.z}, 28.0f, false, true);
            }
            if (outside) {
                if (horizontalDistance(g.figure.pos, *outside) > 1.5f) {
                    n.setTarget(intern.agent, *outside);
                } else {
                    n.stopAgent(intern.agent);
                }
                return;
            }
        }
        // Climbable enemies first check the nearest climbable point to the target (e.g. ledge/container),
        // before spreading across the map for truly unreachable targets (e.g. 9m hall roof).
        const bool canClimb = g.type == EnemyType::Rusher || g.type == EnemyType::Soldier ||
                              g.type == EnemyType::Infiltrator || g.type == EnemyType::Bomber ||
                              g.type == EnemyType::Phantom || g.type == EnemyType::K9;
        bool set = false;
        if (canClimb) {
            if (const auto nearPt = n.nearestPoint(target, 4.0f, true)) {
                set = n.setTarget(intern.agent, *nearPt);
            }
        }
        if (!set) {
            // Target is not on any walkable surface (e.g. player standing on a roof without stairs):
            // instead of idling at spawn, spread out across the map (Ammar, 25.11.2026).
            if (const auto spread = scatterOnMap(avoidBldgs, &n)) {
                n.setTarget(intern.agent, *spread);
            }
        }
    }
}

// Stuck? Anyone trying to move who has made no progress for over 2.5s (e.g. head-to-head in a doorway)
// steps aside briefly: moves a few meters to the side and re-decides. Anyone who sees the player nearby
// is not stuck, they are in a firefight and stay put (Ammar, 24.11.2026: "clump up and don't advance").
void Game::resolveJam(std::size_t index, float distance) {
    SoldierInternal& intern = soldiers_[index];
    Navigation& n = navForSoldier(index);
    intern.yieldCooldown = std::max(intern.yieldCooldown - DT, 0.0f);
    if (n.isClimbing(intern.agent)) return;

    // Fair re-peek protection: if a direct-fire enemy (excluding Sniper/Grenadier) loses line of sight
    // in combat for a while, they need a brief reaction time on reappearance instead of 0ms instant hits.
    const EnemyType enemyType = s_.soldiers[index].type;
    const bool avoidBldgs = enemyType == EnemyType::Sniper || enemyType == EnemyType::CommanderVex;
    if (intern.ai == Ai::Combat && !intern.sees && intern.targetSentryId == 0 && intern.withoutSight >= 0.65f &&
        enemyType != EnemyType::Sniper && enemyType != EnemyType::Grenadier) {
        const float reactFactor =
            (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive)
                ? values_->waveRisk.aggressiveReactionFactor
                : 1.0f;
        intern.reaction = std::max(intern.reaction, 0.55f * values_->soldier.reactionTime * reactFactor);
    }

    // Co-op anti-camp push (every tick): if an enemy stands within the radius of an isolated downed player
    // (and is not fighting right next to a standing player), they actively push >= 10.5m away toward standing teammates.
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    if (state.hasIsolated() && !enemiesStandStill_ && intern.staggerTimer <= 0.0f && !enemyBlinded(index)) {
        const Vec3 pos = s_.soldiers[index].figure.pos;
        const bool fightingNear = intern.sees && horizontalDistance(pos, s_.player.pos) < DOWNED_COMBAT_NEAR;
        const int downedIdx = fightingNear ? -1 : state.nearIsolatedDowned(pos, DOWNED_ANTI_CAMP_RADIUS);
        if (downedIdx >= 0) {
            const Vec3 downedPos = state.isolatedDowned[static_cast<std::size_t>(downedIdx)];
            const bool mustBackOff = !n.isMoving(intern.agent) || intern.cover >= 0 ||
                                     n.stuckTime(intern.agent) > 1.0f ||
                                     movingTowardDowned(pos, intern.vel, downedPos);
            if (mustBackOff) {
                if (intern.cover >= 0) {
                    covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
                    intern.cover = -1;
                }
                const EnemyType type = s_.soldiers[index].type;
                if (type == EnemyType::Sniper) {
                    findSniperVantage(index, s_.player.pos, true);
                    if (!intern.hasVantage) {
                        if (const auto evade = findEvadeTargetFromDowned(
                                n, state, pos, s_.player.pos, downedPos, true, values_->sniperEnemy.holdDistance,
                                map_.buildings, map_.entrances, rng_, index)) {
                            setMoveTarget(index, *evade, true);
                        }
                    }
                } else {
                    const float minStand = type == EnemyType::Grenadier ? values_->grenadier.rangeMin + 2.0f : 0.0f;
                    if (const auto evade = findEvadeTargetFromDowned(
                            n, state, pos, s_.player.pos, downedPos, avoidBldgs, minStand,
                            map_.buildings, map_.entrances, rng_, index)) {
                        setMoveTarget(index, *evade, true);
                    }
                }
                intern.aiTimer = std::max(intern.aiTimer, 0.45f);
                return;
            }
        }
    }

    if (intern.yieldCooldown > 0.0f || enemiesStandStill_ || n.stuckTime(intern.agent) <= 2.5f) return;
    if (!n.isMoving(intern.agent)) return; // standing at target (e.g. in cover): not stuck
    if (intern.sees && distance < 10.0f) return;
    if (const auto spot = n.randomPoint(s_.soldiers[index].figure.pos, 4.0f, rng_)) {
        if (avoidBldgs && inBuilding(*spot)) return;
        // The Sniper does not step aside into a building or toward the player.
        if (s_.soldiers[index].type == EnemyType::Sniper &&
            horizontalDistance(*spot, s_.player.pos) <
                horizontalDistance(s_.soldiers[index].figure.pos, s_.player.pos) - 1.0f) {
            return;
        }
        if (state.hasIsolated() && state.nearIsolatedDowned(*spot, DOWNED_ANTI_CAMP_RADIUS) >= 0 &&
            state.minDistToIsolatedDowned(*spot) < state.minDistToIsolatedDowned(s_.soldiers[index].figure.pos)) {
            return;
        }
        // Give up chosen cover: otherwise they would wait in the open after dodging,
        // thinking they are still on their way there.
        if (intern.cover >= 0) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
        intern.cover = -1;
        setMoveTarget(index, *spot, true);
        intern.aiTimer = rng_.range(1.0f, 1.8f);
        intern.yieldCooldown = 4.0f;
    }
}

// Stop to shoot. But not in the middle of stairs, a doorway, or right in front of one: there they block
// everyone behind them (Ammar, 24.11.2026: "clump up and don't advance"). If someone behind wants to pass,
// walk slowly toward the player until out of the way. If nobody is behind (e.g. alone on catwalk), stop as usual.
void Game::stopEnemy(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    Navigation& n = navForSoldier(index);
    const EnemyType type = s_.soldiers[index].type;
    const bool avoidBldgs = type == EnemyType::Sniper || type == EnemyType::CommanderVex;
    // Co-op: never stop and camp inside the protection zone of an isolated downed player!
    if (coopActive_ && !enemiesStandStill_ && intern.staggerTimer <= 0.0f && !enemyBlinded(index)) {
        const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
        const Vec3 pos = s_.soldiers[index].figure.pos;
        const bool fightingNear = intern.sees && horizontalDistance(pos, s_.player.pos) < DOWNED_COMBAT_NEAR;
        if (state.hasIsolated() && !fightingNear) {
            const int downedIdx = state.nearIsolatedDowned(pos, DOWNED_STOP_MIN);
            if (downedIdx >= 0) {
                const Vec3 downedPos = state.isolatedDowned[static_cast<std::size_t>(downedIdx)];
                if (intern.cover >= 0) {
                    covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
                    intern.cover = -1;
                }
                if (n.isMoving(intern.agent) && movingAwayFromDowned(pos, intern.vel, downedPos)) {
                    return;
                }
                const bool sniper = type == EnemyType::Sniper;
                const float minStand = sniper ? values_->sniperEnemy.holdDistance
                                              : (type == EnemyType::Grenadier ? values_->grenadier.rangeMin + 2.0f : 0.0f);
                if (const auto evade = findEvadeTargetFromDowned(
                        n, state, pos, s_.player.pos, downedPos, avoidBldgs, minStand,
                        map_.buildings, map_.entrances, rng_, index)) {
                    setMoveTarget(index, *evade, true);
                    return;
                }
            }
        }
    }
    const bool inWay = n.isTight(intern.agent) && n.othersWantPast(intern.agent, 3.5f) &&
                       horizontalDistance(s_.soldiers[index].figure.pos, intern.lastPos) > 1.5f;
    // The Sniper never walks toward the player, not even to make room.
    if (!inWay || type == EnemyType::Sniper) {
        n.stopAgent(intern.agent);
        intern.hasVantage = false; // Sniper: stops here; does not continue the rest of the path on their own
        return;
    }
    setMoveTarget(index, intern.lastPos, false); // stops automatically if enemy is blinded
    // Soldiers don't shoot at a full run (over 1.5 m/s): here they walk slowly enough to keep firing.
    if (type == EnemyType::Soldier && !enemiesStandStill_) n.setSpeed(intern.agent, 1.4f);
}

void Game::moveEnemyFigure(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const Navigation& n = navForSoldier(index);
    Figure& f = g.figure;
    if (s_.vex.active && s_.vex.soldierIndex == static_cast<int>(index) && (s_.vex.landingActive || s_.vex.jumpActive)) {
        intern.vel = {};
        f.stride = 0.0f;
        g.move = {};
        return;
    }
    const Vec3 pos = n.position(intern.agent);
    intern.vel = n.velocity(intern.agent);
    const float speed = length(horizontal(intern.vel));
    f.pos = pos;

    if (n.isClimbing(intern.agent)) {
        // Do not carry upward momentum into a potential ragdoll while mantling: if killed on a wall, they fall!
        if (intern.vel.y > 0.0f) intern.vel.y = 0.0f;
        // Smooth climb animation: turn toward wall/climb direction, move hands/legs in climb rhythm.
        const float climbTarget = n.isClimbingUp(intern.agent) ? 1.0f : 0.45f;
        f.climb = approach(f.climb, climbTarget, 8.0f * DT);
        f.aim = approach(f.aim, 0.0f, 8.0f * DT);
        f.crouch = approach(f.crouch, 0.0f, 8.0f * DT);
        g.move = lerp(g.move, Vec3{}, 0.35f);
        const float diff = angleDiff(f.yaw, n.climbDirection(intern.agent));
        const float turn = degToRad(540.0f) * DT;
        f.yaw += std::clamp(diff, -turn, turn);
        f.walkPhase += 2.0f * PI * 1.45f * DT;
        f.stride = approach(f.stride, 1.0f, 6.0f * DT);
        return;
    }
    f.climb = approach(f.climb, 0.0f, 8.0f * DT);

    // Visual only (M5e): actual movement direction, lightly smoothed (otherwise paths jitter).
    g.move = lerp(g.move, horizontal(intern.vel), 0.3f);

    // Facing: toward player in combat (enemyCombat turns them), otherwise along movement direction.
    // A soldier running in combat (over 1.5 m/s, e.g. to cover) does not shoot, and enemyCombat does
    // not turn them. Previously nobody turned them in that case: they ran sideways or backward with
    // frozen facing (Ammar, 24.11.2026: "weirdly backwards"). Now they face their movement direction.
    // Same for Grenadier and Sniper: they also only shoot while standing.
    const bool shootsOnlyStanding =
        g.type == EnemyType::Soldier || g.type == EnemyType::Grenadier || g.type == EnemyType::Sniper;
    const bool runningInCombat = shootsOnlyStanding && speed > 1.5f;
    const bool facesPlayer = intern.ai == Ai::Combat && (intern.sees || intern.targetSentryId != 0 || speed < 0.5f) && !runningInCombat;
    if (!facesPlayer && speed > 0.3f && intern.staggerTimer <= 0.0f) {
        const float diff = angleDiff(f.yaw, std::atan2(intern.vel.x, intern.vel.z));
        const float turnRate = g.type == EnemyType::Shieldbearer ? values_->shieldbearer.turnSpeed : values_->soldier.turnSpeed;
        const float turn = degToRad(turnRate) * DT;
        f.yaw += std::clamp(diff, -turn, turn);
    }
    f.walkPhase += 2.0f * PI * speed / STEP_CYCLE * DT;
    f.stride = approach(f.stride, std::clamp(speed / 2.0f, 0.0f, 1.0f), 5.0f * DT);
    // Enemy footsteps (only audible near the player).
    // Juggernaut stomps (heavy and heard from afar), Infiltrator sneaks (only very close and quiet).
    intern.stepDist += speed * DT;
    if (intern.stepDist >= (g.type == EnemyType::Juggernaut ? 0.75f : 0.9f)) {
        intern.stepDist = 0.0f;
        const float toPlayer = length(f.pos - s_.player.pos);
        if (g.type == EnemyType::Juggernaut) {
            if (toPlayer < values_->juggernaut.stepHearRange) emit(EventKind::EnemyStepHeavy, f.pos, 1.0f);
        } else if (g.type == EnemyType::Infiltrator) {
            if (toPlayer < 8.0f) emit(EventKind::EnemyFootstep, f.pos, 0.3f);
        } else if (toPlayer < 30.0f) {
            emit(EventKind::EnemyFootstep, f.pos, std::clamp(speed / 5.0f, 0.3f, 1.0f));
        }
    }
    if (g.type == EnemyType::Sniper) followSniperPath(index);
}

// ---------------------------------------------------------------------------
// Choose cover
// ---------------------------------------------------------------------------

int Game::chooseCover(std::size_t index) {
    const SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const BehaviorValues& v = values_->behavior;
    const Vec3 playerPos = intern.lastPos;
    const Vec3 playerEye = playerPos + Vec3{0.0f, s_.player.eyeHeight, 0.0f};
    const Vec3 playerChest = playerPos + Vec3{0.0f, 1.1f, 0.0f};
    const Vec3 fromPlayer = normalized(horizontal(g.figure.pos - playerPos));
    const float curDist = horizontalDistance(g.figure.pos, playerPos);
    const bool flank = rng_.unit() < v.flankChance;
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);

    // Cheap distance pre-selection, then check the best candidates in detail.
    struct Candidate {
        int index;
        float score;
    };
    std::vector<Candidate> candidates;
    for (std::size_t c = 0; c < covers_.size(); ++c) {
        const Cover& d = covers_[c];
        if (d.occupied >= 0 && d.occupied != static_cast<int>(index)) continue;
        if (state.hasIsolated() && state.nearIsolatedDowned(d.pos, DOWNED_COVER_MIN) >= 0) continue;
        const float toEnemy = length(d.pos - g.figure.pos);
        if (toEnemy > v.coverRadius || std::fabs(d.pos.y - g.figure.pos.y) > 6.0f) continue;
        const float toPlayer = horizontalDistance(d.pos, playerPos);
        if (toPlayer < 5.0f || toPlayer > 26.0f) continue;
        // Cover must lie between the point and the player: the face points away from the player.
        const Vec3 toCover = normalized(horizontal(d.pos - playerPos));
        if (dot(d.outward, toCover) < 0.3f) continue;
        float score = -std::fabs(toPlayer - 11.5f) - 0.5f * toEnemy;
        // Don't run away cowardly from the player: heavily penalize retreat covers!
        if (toPlayer > curDist + 3.0f) score -= 22.0f;
        if (flank) {
            // Flanking: points to the side of the player, perpendicular to current direction.
            const float side = std::fabs(dot(toCover, Vec3{-fromPlayer.z, 0.0f, fromPlayer.x}));
            score += side > 0.7f ? 15.0f : -10.0f;
        }
        candidates.push_back({static_cast<int>(c), score});
    }
    const std::size_t checkCount = std::min<std::size_t>(candidates.size(), 10);
    std::partial_sort(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(checkCount), candidates.end(),
                      [](const Candidate& a, const Candidate& b) { return a.score > b.score; });

    int best = -1;
    float bestScore = -1.0e9f;
    Vec3 bestPeekPos;
    for (std::size_t k = 0; k < checkCount; ++k) {
        const Cover& d = covers_[static_cast<std::size_t>(candidates[k].index)];
        // Protected: from the player's view, the enemy there (crouched or standing) is not visible.
        const bool protectedPos = !lineOfSightClear(d.pos + Vec3{0.0f, d.tall ? 1.5f : ENEMY_EYE_CROUCHED, 0.0f}, playerEye);
        if (!protectedPos) continue;
        // Line of fire: over low cover or beside tall cover.
        Vec3 peekPos = d.pos;
        bool hasShot = false;
        if (!d.tall) {
            hasShot = lineOfSightClear(d.pos + Vec3{0.0f, SOLDIER_EYE_HEIGHT, 0.0f}, playerChest);
        } else {
            for (float side : {1.0f, -1.0f}) {
                const Vec3 beside = d.pos + d.along * (side * PEEK_SIDE);
                const auto ground = nav_.nearestPoint(beside, 0.4f);
                if (!ground) continue;
                if (lineOfSightClear(*ground + Vec3{0.0f, SOLDIER_EYE_HEIGHT, 0.0f}, playerChest)) {
                    peekPos = *ground;
                    hasShot = true;
                    break;
                }
            }
        }
        const float score = candidates[k].score + (hasShot ? 10.0f : 0.0f);
        if (score > bestScore) {
            bestScore = score;
            best = candidates[k].index;
            bestPeekPos = peekPos;
        }
    }
    if (best >= 0) {
        if (intern.cover >= 0 && intern.cover != best) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
        intern.cover = best;
        intern.peekPos = bestPeekPos;
        intern.flanking = flank;
        intern.peeking = false;
        intern.phaseTimer = 0.0f;
        intern.noLineOfFire = 0.0f;
        covers_[static_cast<std::size_t>(best)].occupied = static_cast<int>(index);
    }
    return best;
}

// ---------------------------------------------------------------------------
// Decide (staggered, not every tick)
// ---------------------------------------------------------------------------

void Game::thinkEnemy(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const PerceptionValues& pv = values_->perception;
    const BehaviorValues& v = values_->behavior;
    Navigation& n = navForSoldier(index);
    const bool avoidBldgs = g.type == EnemyType::Sniper || g.type == EnemyType::CommanderVex;
    intern.aiTimer = rng_.range(0.6f, 1.4f);
    if (intern.staggerTimer > 0.0f || (g.blinded > 0.0f && intern.flashlightTime <= 0.0f)) return; // staggered or blinded
    if (n.isClimbing(intern.agent)) {
        intern.aiTimer = 0.2f;
        return;
    }

    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    if (state.hasIsolated() && !enemiesStandStill_) {
        const Vec3 pos = g.figure.pos;
        const bool fightingNear = intern.sees && horizontalDistance(pos, s_.player.pos) < DOWNED_COMBAT_NEAR;
        const int downedIdx = fightingNear ? -1 : state.nearIsolatedDowned(pos, DOWNED_ANTI_CAMP_RADIUS);
        if (downedIdx >= 0) {
            if (intern.cover >= 0) {
                covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
                intern.cover = -1;
            }
            const Vec3 downedPos = state.isolatedDowned[static_cast<std::size_t>(downedIdx)];
            if (g.type == EnemyType::Sniper) {
                findSniperVantage(index, s_.player.pos, true);
                if (!intern.hasVantage) {
                    if (const auto evade = findEvadeTargetFromDowned(
                            n, state, pos, s_.player.pos, downedPos, true, values_->sniperEnemy.holdDistance,
                            map_.buildings, map_.entrances, rng_, index)) {
                        setMoveTarget(index, *evade, true);
                    }
                }
            } else {
                const float minStand = g.type == EnemyType::Grenadier ? values_->grenadier.rangeMin + 2.0f : 0.0f;
                if (const auto evade = findEvadeTargetFromDowned(
                        n, state, pos, s_.player.pos, downedPos, avoidBldgs, minStand,
                        map_.buildings, map_.entrances, rng_, index)) {
                    setMoveTarget(index, *evade, true);
                }
            }
            intern.aiTimer = 0.55f;
            return;
        }
    }

    // The Sniper decides in all three states: seeks an outdoor vantage point at range
    // instead of running toward the player like the others (Ammar, 25.11.2026).
    if (g.type == EnemyType::Sniper) {
        thinkSniper(index);
        return;
    }

    switch (intern.ai) {
    case Ai::Search: {
        if (n.isMoving(intern.agent)) return;
        // Occasionally learns roughly where the player is (radio) to keep up the pressure.
        // If the player is not on any walkable surface, spread across the whole map.
        if (rng_.unit() < 0.3f) {
            if (const auto center = n.randomPoint(s_.player.pos, pv.searchRadius, rng_);
                center && (!avoidBldgs || !inBuilding(*center))) {
                intern.searchCenter = *center;
            } else if (const auto spread = scatterOnMap(avoidBldgs, &n)) {
                intern.searchCenter = *spread;
            }
        }
        if (state.hasIsolated() && state.nearIsolatedDowned(intern.searchCenter, DOWNED_COVER_MIN) >= 0) {
            intern.searchCenter = s_.player.pos;
        }
        std::optional<Vec3> target;
        const int attempts = state.hasIsolated() ? 4 : 1;
        for (int k = 0; k < attempts; ++k) {
            const auto cand = n.randomPoint(intern.searchCenter, 12.0f, rng_);
            if (!cand) break;
            if (avoidBldgs && inBuilding(*cand)) continue;
            if (!state.hasIsolated() || state.nearIsolatedDowned(*cand, DOWNED_COVER_MIN) < 0) {
                target = cand;
                break;
            }
        }
        if (target) {
            setMoveTarget(index, *target, false);
        } else if (state.hasIsolated()) {
            const int bIdx = state.nearIsolatedDowned(g.figure.pos, 1.0e8f);
            const Vec3 bPos = bIdx >= 0 ? state.isolatedDowned[static_cast<std::size_t>(bIdx)] : state.isolatedDowned[0];
            if (const auto evade = findEvadeTargetFromDowned(
                    n, state, g.figure.pos, s_.player.pos, bPos, avoidBldgs, 0.0f,
                    map_.buildings, map_.entrances, rng_, index)) {
                intern.searchCenter = *evade;
                setMoveTarget(index, *evade, false);
            }
        } else if (const auto spread = scatterOnMap(avoidBldgs, &n)) {
            intern.searchCenter = *spread;
            setMoveTarget(index, *spread, false);
        }
        intern.aiTimer = rng_.range(2.0f, 4.0f); // look around briefly, then continue
        break;
    }
    case Ai::Investigate: {
        if (n.isMoving(intern.agent)) return;
        intern.investigateRem -= intern.aiTimer;
        if (intern.investigateRem <= 0.0f) {
            intern.ai = Ai::Search;
            intern.searchCenter = intern.lastPos;
            return;
        }
        std::optional<Vec3> target;
        const int attempts = state.hasIsolated() ? 4 : 1;
        for (int k = 0; k < attempts; ++k) {
            const auto cand = n.randomPoint(intern.lastPos, 6.0f, rng_);
            if (!cand) break;
            if (avoidBldgs && inBuilding(*cand)) continue;
            if (!state.hasIsolated() || state.nearIsolatedDowned(*cand, DOWNED_COVER_MIN) < 0) {
                target = cand;
                break;
            }
        }
        if (target) {
            setMoveTarget(index, *target, false);
        } else if (state.hasIsolated()) {
            const int bIdx = state.nearIsolatedDowned(g.figure.pos, 1.0e8f);
            const Vec3 bPos = bIdx >= 0 ? state.isolatedDowned[static_cast<std::size_t>(bIdx)] : state.isolatedDowned[0];
            if (const auto evade = findEvadeTargetFromDowned(
                    n, state, g.figure.pos, s_.player.pos, bPos, avoidBldgs, 0.0f,
                    map_.buildings, map_.entrances, rng_, index)) {
                setMoveTarget(index, *evade, false);
            }
        } else if (const auto spread = scatterOnMap(avoidBldgs, &n)) {
            setMoveTarget(index, *spread, false);
        }
        break;
    }
    case Ai::Combat: {
        // Stays in combat this long without seeing the player (long enough for a grenade).
        float forget = std::max(values_->soldier.forgetDelay + 3.0f, values_->enemyGrenade.hiddenDelay + 4.0f);
        // Grenadier keeps firing behind cover for a while. (Sniper lurks for 30s: thinkSniper.)
        if (g.type == EnemyType::Grenadier) forget = std::max(forget, values_->grenadier.noSightMaxTime + 6.0f);
        if (!intern.sees && intern.withoutSight > forget) {
            // Lost sight: go to last known position and search there.
            intern.ai = Ai::Investigate;
            intern.investigateRem = v.searchAfterContact;
            if (intern.cover >= 0) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
            intern.cover = -1;
            g.figure.crouch = std::min(g.figure.crouch, 1.0f);
            setMoveTarget(index, intern.lastPos, true);
            return;
        }
        if (g.type == EnemyType::Rusher) {
            // Sprints at the player (and climbs onto containers/platforms); only stops when close at same height.
            const float d = horizontalDistance(g.figure.pos, intern.lastPos);
            const bool diffHeight = std::fabs(g.figure.pos.y - intern.lastPos.y) > 1.0f;
            if (d > 3.5f || diffHeight || !intern.sees) setMoveTarget(index, intern.lastPos, true);
            else stopEnemy(index);
            intern.aiTimer = 0.4f;
            return;
        }
        if (g.type == EnemyType::Armored) {
            // Advances slowly until close enough with clear line of sight.
            const float d = horizontalDistance(g.figure.pos, intern.lastPos);
            if (!intern.sees || d > values_->armored.combatDistance) setMoveTarget(index, intern.lastPos, false);
            else stopEnemy(index);
            intern.aiTimer = 0.6f;
            return;
        }
        // New enemies (24.11.2026): custom rules per type.
        if (g.type == EnemyType::Juggernaut) {
            thinkJuggernaut(index);
            return;
        }
        if (g.type == EnemyType::Infiltrator) {
            thinkInfiltrator(index);
            return;
        }
        if (g.type == EnemyType::Grenadier) {
            thinkGrenadier(index);
            return;
        }
        if (g.type == EnemyType::Bomber) {
            thinkBomber(index);
            return;
        }
        if (g.type == EnemyType::Shieldbearer) {
            thinkShield(index);
            return;
        }
        if (g.type == EnemyType::Pyro) {
            thinkPyromaniac(index);
            return;
        }
        if (g.type == EnemyType::Phantom) {
            thinkPhantom(index);
            return;
        }
        if (g.type == EnemyType::Technician) {
            thinkEngineer(index);
            return;
        }
        if (g.type == EnemyType::CommanderVex) {
            thinkVex(index);
            return;
        }
        if (g.type == EnemyType::K9) {
            thinkK9(index);
            return;
        }
        // Soldier: throw grenade if player hides for a long time.
        if (enemyThrowsGrenade(index)) return;
        const float curDist = horizontalDistance(g.figure.pos, s_.player.pos);
        // Soldiers don't engage from absurd sniper distances: over 28m, advance closer first!
        if (curDist > 28.0f) {
            if (intern.cover >= 0) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
            intern.cover = -1;
            setMoveTarget(index, intern.lastPos, true);
            intern.aiTimer = rng_.range(0.6f, 1.1f);
            break;
        }
        // Anti-camp: if the soldier has no line of fire for a while (e.g. player camps inside/upstairs),
        // don't stay cowardly in cover outside; actively advance and push!
        if ((!intern.sees && intern.withoutSight > 5.5f) || intern.noLineOfFire > 2.6f) {
            if (intern.cover >= 0) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
            intern.cover = -1;
            intern.noLineOfFire = 0.0f;
            setMoveTarget(index, intern.lastPos, true);
            intern.aiTimer = rng_.range(0.8f, 1.4f);
            break;
        }
        // In close quarters don't turn around and run away; hold ground and shoot!
        if (intern.sees && curDist < 8.5f) {
            if (intern.cover >= 0) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
            intern.cover = -1;
            if (curDist > 5.5f) setMoveTarget(index, intern.lastPos, false);
            else stopEnemy(index);
            intern.aiTimer = rng_.range(0.7f, 1.2f);
            break;
        }
        // Check cover: is it still good? Otherwise find new cover.
        bool needNewCover = intern.cover < 0;
        if (intern.cover >= 0) {
            const Cover& d = covers_[static_cast<std::size_t>(intern.cover)];
            const float toPlayer = horizontalDistance(d.pos, s_.player.pos);
            const bool arrived = horizontalDistance(g.figure.pos, d.pos) < 0.7f;
            // Player sees them behind cover (flanked) or is too close.
            const bool flanked = arrived && !intern.peeking &&
                                 lineOfSightClear(d.pos + Vec3{0.0f, d.tall ? 1.5f : ENEMY_EYE_CROUCHED, 0.0f}, eye());
            const bool tooCloseToDowned = state.hasIsolated() && state.nearIsolatedDowned(d.pos, DOWNED_STOP_MIN) >= 0;
            if (toPlayer < 5.0f || flanked || tooCloseToDowned) needNewCover = true;
        }
        if (needNewCover) {
            if (chooseCover(index) >= 0) {
                setMoveTarget(index, covers_[static_cast<std::size_t>(intern.cover)].pos, true);
            } else if (intern.sees) {
                stopEnemy(index); // no cover: stop and shoot
            } else {
                setMoveTarget(index, intern.lastPos, true);
            }
        }
        intern.aiTimer = rng_.range(0.9f, 1.6f);
        break;
    }
    }
}

// ---------------------------------------------------------------------------
// Combat (every tick): turn, peek, shoot
// ---------------------------------------------------------------------------

void Game::enemyCombat(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    if (navForSoldier(index).isClimbing(intern.agent)) {
        // While mantling both hands are busy (no shooting/stabbing; enemy remains fully hittable).
        f.aim = approach(f.aim, 0.0f, 8.0f * DT);
        f.crouch = approach(f.crouch, 0.0f, 8.0f * DT);
        return;
    }
    const BehaviorValues& v = values_->behavior;
    const SoldierValues& sv = values_->soldier;
    // New enemies (24.11.2026) fight by their own rules.
    switch (g.type) {
    case EnemyType::Juggernaut: fightJuggernaut(index, distance); return;
    case EnemyType::Infiltrator: fightInfiltrator(index, distance); return;
    case EnemyType::Grenadier: fightGrenadier(index); return;
    case EnemyType::Sniper: fightSniper(index, distance); return;
    case EnemyType::Bomber: fightBomber(index, distance); return;
    case EnemyType::Shieldbearer: fightShield(index, distance); return;
    case EnemyType::Pyro: fightPyromaniac(index, distance); return;
    case EnemyType::Phantom: fightPhantom(index, distance); return;
    case EnemyType::Technician: fightEngineer(index, distance); return;
    case EnemyType::CommanderVex: (void)distance; moveVex(index); return;
    case EnemyType::K9: fightK9(index, distance); return;
    default: break;
    }
    f.aim = approach(f.aim, 1.0f, 5.0f * DT);

    // In cover: alternate peeking (standing up or stepping aside to shoot) and hiding (crouching).
    float crouchTarget = 0.0f;
    if (g.type == EnemyType::Soldier && intern.cover >= 0) {
        const Cover& d = covers_[static_cast<std::size_t>(intern.cover)];
        const bool atSpot = horizontalDistance(f.pos, d.pos) < 0.7f || horizontalDistance(f.pos, intern.peekPos) < 0.7f;
        if (atSpot) {
            intern.phaseTimer -= DT;
            if (intern.phaseTimer <= 0.0f) {
                intern.peeking = !intern.peeking;
                intern.phaseTimer = intern.peeking ? rng_.range(v.peekMin, v.peekMax)
                                                   : rng_.range(v.hideMin, v.hideMax);
                if (d.tall) setMoveTarget(index, intern.peeking ? intern.peekPos : d.pos, false);
            }
            if (!intern.peeking) crouchTarget = d.tall ? 0.3f : 1.0f;
            if (intern.peeking && !intern.sees) intern.noLineOfFire += DT;
            if (intern.peeking && intern.sees) intern.noLineOfFire = 0.0f;
        }
    }
    f.crouch = approach(f.crouch, crouchTarget, 4.0f * DT);

    if (!intern.sees || s_.player.dead || s_.player.downed || s_.player.bledOut) return;
    const float speed = length(horizontal(intern.vel));
    // Soldiers don't shoot at a full run and don't shoot while hidden in cover.
    if (g.type == EnemyType::Soldier && (speed > 1.5f || (intern.cover >= 0 && f.crouch > 0.5f))) return;
    if (g.blinded > 0.0f && intern.flashlightTime <= 0.0f) return; // blinded by flash

    const float diff = angleDiff(f.yaw, yawTo(f.pos, s_.player.pos));
    const float turn = degToRad(sv.turnSpeed) * DT;
    f.yaw += std::clamp(diff, -turn, turn);
    if (std::fabs(diff) > 0.25f) return;

    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        return;
    }
    if (g.type == EnemyType::Rusher) {
        const RusherValues& rv = values_->rusher;
        if (distance > rv.range) return;
        intern.shotTimer -= DT;
        if (intern.shotTimer <= 0.0f) {
            enemyShoots(index, 0.0f);
            intern.shotTimer = rv.fireInterval * rng_.range(0.9f, 1.2f);
        }
        return;
    }
    const bool armored = g.type == EnemyType::Armored;
    // Soldiers and Armored units only shoot at realistic combat range (long range is for the Sniper).
    if (distance > (armored ? 32.0f : 30.0f)) return;
    const float fireRate = armored ? values_->armored.fireRate : sv.fireRate;
    const int burst = armored ? values_->armored.burstCount : sv.burstCount;
    const float pause = armored ? values_->armored.burstPause : sv.burstPause;
    if (intern.pause > 0.0f) {
        intern.pause -= DT;
        return;
    }
    intern.shotTimer -= DT;
    while (intern.shotTimer <= 0.0f && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
        enemyShoots(index, std::clamp(intern.shotTimer + DT, 0.0f, DT));
        intern.shotTimer += 60.0f / fireRate;
        if (++intern.inBurst >= burst) {
            intern.inBurst = 0;
            intern.pause = pause * rng_.range(0.8f, 1.3f);
            intern.shotTimer = 0.0f;
            break;
        }
    }
}

void Game::enemyShoots(std::size_t index, float offset) {
    // Wave 2 turret: enemies can shoot at a player turret (core/game_ks_turret.cpp).
    if (ksTurretEnemyShot(index, offset)) return;
    const SoldierState& g = s_.soldiers[index];
    const SoldierInternal& intern = soldiers_[index];
    const PlayerState& player = s_.player;
    if (player.dead || player.downed || player.bledOut) return;
    const Figure& f = g.figure;
    const FigurePose pose = computePose(f);
    Vec3 muzzle = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
    if (g.type == EnemyType::Shieldbearer) {
        // Pistol is aimed past the right edge of the shield (matching rendering).
        const ShieldGeometry sg = computeShield(f, g.shieldOpen);
        muzzle = transformPoint(sg.frame, {-0.35f, 0.24f, 0.16f});
    }
    Vec3 target = player.pos + Vec3{0.0f, player.eyeHeight * 0.7f, 0.0f};
    const float distance = length(target - muzzle);
    const Vec3 playerMoveFlat = horizontal(player.moving);
    const float playerSpeed = length(playerMoveFlat);
    const float walkBase = std::max(values_->player.walkSpeed, 0.1f);
    const float speedRatio = playerSpeed / walkBase;
    const bool sprinting = speedRatio > 1.15f;
    // Blinded by flashlight: worse accuracy.
    const PerceptionValues& pv = values_->perception;
    // Skeleton 29.11.2026 (group "airstrike"): jammer pulse, cryo slow & EMP disruption also reduce enemy accuracy.
    const float cryoAcc = intern.cryoTimer > 0.0f ? std::clamp(values_->cryoGrenade.accuracyFactor, 0.1f, 1.0f) : 1.0f;
    const float empAcc = intern.empDisruptTimer > 0.0f ? 0.65f : 1.0f;
    const float lamp = (intern.flashlightTime > 0.0f && intern.flashlightTime < pv.flashlightMax ? pv.flashlightHitFactor : 1.0f) *
                       ksJamPulseHitFactor(index) * cryoAcc * empAcc;

    // Fair movement, strafe, slide, jump, crouch, and run spread (for non-Snipers):
    // rewards dodging, lateral strafing, sliding, and cover instead of laser accuracy.
    const Vec3 sightFlat = horizontal(target - muzzle);
    const float sightFlatL = length(sightFlat);
    float lateralFrac = 0.0f; // 0 = straight toward/away from enemy, 1 = pure lateral strafe
    if (playerSpeed > 0.25f && sightFlatL > 0.25f) {
        const float longitudinal =
            std::fabs(dot(playerMoveFlat * (1.0f / playerSpeed), sightFlat * (1.0f / sightFlatL)));
        lateralFrac = std::sqrt(std::max(0.0f, 1.0f - longitudinal * longitudinal));
    }
    const float sprintFactor = std::clamp(values_->soldier.hitMoving, 0.2f, 1.0f);
    float moveFactor = 1.0f;
    if (sprinting) {
        moveFactor = sprintFactor;
        if (speedRatio > 1.45f) {
            moveFactor *= lerp(1.0f, 0.85f, std::clamp((speedRatio - 1.45f) / 0.6f, 0.0f, 1.0f));
        }
    } else if (speedRatio > 0.25f) {
        const float walkFrac = std::clamp((speedRatio - 0.25f) / 0.90f, 0.0f, 1.0f);
        moveFactor = lerp(1.0f, lerp(1.0f, sprintFactor, 0.55f), walkFrac);
    }
    if (speedRatio > 0.45f) moveFactor *= (1.0f - 0.22f * lateralFrac);
    if (player.sliding) moveFactor *= 0.68f;
    else if (player.crouchRatio > 0.5f) moveFactor *= 0.88f;
    if (!player.onGround) moveFactor *= 0.78f;

    // Shooter movement: firing on the full run (e.g. Rusher, Infiltrator) scatters noticeably more.
    const float enemySpeed = length(horizontal(intern.vel));
    float enemyMoveFactor =
        enemySpeed > 0.8f ? lerp(1.0f, 0.75f, std::clamp((enemySpeed - 0.8f) / 4.5f, 0.0f, 1.0f)) : 1.0f;

    auto miss = [&](float spread) {
        const Vec3 dir = normalized(target - muzzle);
        const Vec3 side = normalized(cross(dir, Vec3{0.0f, 1.0f, 0.0f}));
        const float lat = rng_.range(0.5f, 1.4f) * spread * (rng_.nextInt(2) == 0 ? 1.0f : -1.0f);
        const float up = rng_.range(-0.4f, 0.9f) * spread;
        const Vec3 r = normalized(target + side * lat + Vec3{0.0f, up, 0.0f} - muzzle);
        const RayHit wall = physics_.raycast(muzzle, r, 200.0f);
        const Vec3 end = wall.hit ? wall.pos : muzzle + r * 200.0f;
        if (wall.hit) emitImpact(EventKind::Impact, end, wall.normal, r, 0.6f, offset);
        return end;
    };

    float damageFactor = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                             ? values_->waveRisk.noRegenDamageFactor
                             : 1.0f;
    if (s_.waves.hardcore) damageFactor *= values_->hardcore.enemyDamageFactor;
    auto hitPlayerFromEnemy = [&](float amount) {
        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyGunfire, g.type, -1, false, g.mini});
        damagePlayer(amount * damageFactor, f.pos);
        if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
            soldiers_[index].lastThreatened[static_cast<std::size_t>(activePlayer_)] = 0.0f;
            if (s_.player.downed) {
                soldiers_[index].sees = false;
                soldiers_[index].aiTimer = 0.0f;
            }
        }
    };

    // Partial/full cover check for direct-fire weapons (Sniper has its own penetration logic below):
    // if chest is behind cover and only head peeks out, hit chance is halved;
    // in full cover (or smoke), the shot hits the cover harmlessly instead of shooting through walls.
    float coverFactor = 1.0f;
    bool fullyCovered = false;
    if (g.type != EnemyType::Sniper) {
        const Vec3 eEye = enemyEye(index);
        const bool chestClear = lineOfSightClear(muzzle, target) || lineOfSightClear(eEye, target);
        if (!chestClear) {
            const Vec3 playerHead = eye();
            const bool headClear = lineOfSightClear(muzzle, playerHead) || lineOfSightClear(eEye, playerHead);
            if (headClear) {
                target = playerHead;
                coverFactor = 0.55f;
            } else {
                coverFactor = 0.0f;
                fullyCovered = true;
            }
        }
    }

    if (g.type == EnemyType::Rusher) {
        const RusherValues& rv = values_->rusher;
        float chance = lerp(rv.hitClose, rv.hitDistant,
                           std::clamp((distance - 3.0f) / std::max(rv.range - 3.0f, 1.0f), 0.0f, 1.0f));
        chance *= moveFactor * enemyMoveFactor * coverFactor * lamp;
        int hits = 0;
        if (!fullyCovered) {
            for (int k = 0; k < rv.pellets; ++k) hits += rng_.unit() < chance ? 1 : 0;
            if (hits > 0) hitPlayerFromEnemy(rv.damage * static_cast<float>(hits));
        }
        for (int k = 0; k < 3; ++k) s_.tracers.push_back({muzzle, k < hits ? target : miss(0.6f), 0.0f, false});
        emit(EventKind::EnemyShotgun, muzzle, 1.0f, offset);
        return;
    }
    if (g.type == EnemyType::Sniper) {
        // A heavy shot. Standing still is almost a guaranteed hit; walking or sprinting is much rarer.
        // If the player just ducked behind light wooden cover (crates), the heavy caliber
        // penetrates the cover with reduced damage (penetrationFactor).
        const SniperValues& sn = values_->sniperEnemy;
        float chance = sn.hitStill;
        if (player.sliding) chance = sn.hitSprinting * 0.75f;
        else if (sprinting) chance = sn.hitSprinting;
        else if (playerSpeed > 0.6f * values_->player.walkSpeed) chance = sn.hitMoving; // crouch-sneaking counts as still
        if (!player.onGround) chance *= 0.75f;
        chance *= lamp;

        PenetrationInfo pen;
        const bool directClear = lineOfSightClear(muzzle, target) || lineOfSightClear(enemyEye(index), target);
        bool penetrated = false;
        if (!directClear) {
            penetrated = sniperPenetrationClear(muzzle, target, &pen) || sniperPenetrationClear(enemyEye(index), target, &pen);
        }

        const Vec3 shotDir = normalized(target - muzzle);
        Vec3 end = target;
        if (!directClear && !penetrated) {
            // Hard cover in between: shot hits the wall harmlessly.
            const RayHit wall = physics_.raycast(muzzle, shotDir, distance);
            end = wall.hit ? wall.pos : target;
            if (wall.hit) emitImpact(EventKind::Impact, end, wall.normal, shotDir, 0.9f, offset);
        } else {
            float dmg = sn.damage;
            if (penetrated) {
                dmg *= sn.penetrationFactor;
                emitImpact(EventKind::Impact, pen.entryPos, pen.entryNormal, shotDir, 0.9f, offset);
                emitImpact(EventKind::ExitHole, pen.exitPos, {}, shotDir, 0.9f, offset);
            }
            if (rng_.unit() < chance) {
                hitPlayerFromEnemy(dmg);
            } else if (penetrated) {
                // Miss after penetration: bullet exits the crate and continues behind it.
                const Vec3 side = normalized(cross(shotDir, Vec3{0.0f, 1.0f, 0.0f}));
                const float lat = rng_.range(0.5f, 1.4f) * 0.8f * (rng_.nextInt(2) == 0 ? 1.0f : -1.0f);
                const float up = rng_.range(-0.4f, 0.9f) * 0.8f;
                const Vec3 r = normalized(target + side * lat + Vec3{0.0f, up, 0.0f} - muzzle);
                const Vec3 contStart = pen.exitPos + r * 0.03f;
                const RayHit wall = physics_.raycast(contStart, r, 150.0f);
                end = wall.hit ? wall.pos : contStart + r * 150.0f;
                if (wall.hit) emitImpact(EventKind::Impact, end, wall.normal, r, 0.6f, offset);
            } else {
                end = miss(0.8f);
            }
        }
        s_.tracers.push_back({muzzle, end, 0.0f, false});
        emit(EventKind::EnemySniper, muzzle, 1.0f, offset);
        return;
    }
    // Rifle, MG, LMG, and SMG: single shot, hit chance based on distance (near at nearAt, far at farAt meters).
    float nearHit = values_->soldier.hitClose, farHit = values_->soldier.hitDistant, dmg = values_->soldier.damage;
    float nearAt = 10.0f, farAt = 50.0f;
    EventKind sound = EventKind::EnemyShot;
    if (g.type == EnemyType::Armored) {
        nearHit = values_->armored.hitClose;
        farHit = values_->armored.hitDistant;
        dmg = values_->armored.damage;
        sound = EventKind::EnemyMg;
    } else if (g.type == EnemyType::Juggernaut) {
        nearHit = values_->juggernaut.hitClose;
        farHit = values_->juggernaut.hitDistant;
        dmg = values_->juggernaut.damage;
        sound = EventKind::EnemyLmg;
    } else if (g.type == EnemyType::Infiltrator) {
        nearHit = values_->infiltrator.hitClose;
        farHit = values_->infiltrator.hitDistant;
        dmg = values_->infiltrator.damage;
        nearAt = 3.0f;
        farAt = values_->infiltrator.range;
        sound = EventKind::EnemySmg;
    } else if (g.type == EnemyType::Shieldbearer) {
        nearHit = values_->shieldbearer.hitClose;
        farHit = values_->shieldbearer.hitDistant;
        dmg = values_->shieldbearer.damage;
        nearAt = 5.0f;
        farAt = values_->shieldbearer.range;
        sound = EventKind::EnemyPistol;
    } else if (g.type == EnemyType::Pyro) {
        nearHit = values_->pyro.backupHitClose;
        farHit = values_->pyro.backupHitDistant;
        dmg = values_->pyro.backupDamage;
        nearAt = 6.0f;
        farAt = values_->pyro.backupRange;
        sound = EventKind::EnemyPistol;
    } else if (g.type == EnemyType::Technician) {
        nearHit = values_->technician.hitClose;
        farHit = values_->technician.hitDistant;
        dmg = values_->technician.damage;
        nearAt = 8.0f;
        farAt = values_->technician.range;
        sound = EventKind::EnemyShot;
    } else if (g.type == EnemyType::CommanderVex) {
        nearHit = values_->commanderVex.hitClose;
        farHit = values_->commanderVex.hitDistant;
        dmg = values_->commanderVex.damage;
        nearAt = 10.0f;
        farAt = values_->commanderVex.range;
        sound = EventKind::EnemyMg;
        // Co-op heavy MG scaling (Solo t == 0.0f remains bit-identical; cover/lamp untouched).
        const float vexT = vexCoopOffenseFactor();
        if (vexT > 0.0f) {
            const BossWaveValues& bw = values_->bossWave;
            dmg *= (1.0f + bw.coopGunDamageMaxBonus * vexT);
            const float hitScale = 1.0f + bw.coopGunHitMaxBonus * vexT;
            nearHit = std::min(nearHit * hitScale, 1.0f);
            farHit = std::min(farHit * hitScale, 1.0f);
            const float moveMit = std::clamp(bw.coopGunMovePenaltyReductionMax * vexT, 0.0f, 1.0f);
            moveFactor = lerp(moveFactor, 1.0f, moveMit);
            enemyMoveFactor = lerp(enemyMoveFactor, 1.0f, moveMit);
        }
    }
    // Gentle opening/sighting shot: the 1st shot of a burst scatters slightly wider as a warning shot
    // before the enemy zeroes in (prevents unfair instant lasering).
    float burstRamp = 1.0f;
    if (intern.inBurst == 0) {
        burstRamp = 0.65f;
        if (g.type == EnemyType::CommanderVex) {
            const float vexT = vexCoopOffenseFactor();
            if (vexT > 0.0f) {
                burstRamp = lerp(0.65f, 0.85f, vexT);
            }
        }
    } else if (intern.inBurst == 1 &&
               (g.type == EnemyType::Armored || g.type == EnemyType::Juggernaut || g.type == EnemyType::Infiltrator)) {
        burstRamp = 0.85f;
    }
    float chance = lerp(nearHit, farHit, std::clamp((distance - nearAt) / std::max(farAt - nearAt, 1.0f), 0.0f, 1.0f));
    chance *= moveFactor * enemyMoveFactor * coverFactor * burstRamp * lamp;
    Vec3 end = target;
    if (fullyCovered) {
        const Vec3 dir = normalized(target - muzzle);
        const RayHit wall = physics_.raycast(muzzle, dir, distance);
        end = wall.hit ? wall.pos : miss(1.0f);
        if (wall.hit) emitImpact(EventKind::Impact, end, wall.normal, dir, 0.6f, offset);
    } else if (rng_.unit() < chance) {
        hitPlayerFromEnemy(dmg);
    } else {
        end = miss(1.0f);
    }
    s_.tracers.push_back({muzzle, end, 0.0f, false});
    emit(sound, muzzle, 1.0f, offset);
}

// Throws a frag grenade at where the player was last seen if they hide for a long time.
bool Game::enemyThrowsGrenade(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const EnemyGrenadeValues& eg = values_->enemyGrenade;
    if (g.type != EnemyType::Soldier || intern.grenadeCooldown > 0.0f || enemyGrenadeTimer_ < eg.globalInterval) return false;
    if (intern.sees || intern.withoutSight < eg.hiddenDelay || s_.player.dead || s_.player.downed || s_.player.bledOut) {
        return false;
    }
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    if (state.hasIsolated() && state.nearIsolatedDowned(intern.lastPos, DOWNED_COVER_MIN) >= 0) return false;
    const Vec3 start = g.figure.pos + Vec3{0.0f, 1.7f, 0.0f};
    const Vec3 target = intern.lastPos + Vec3{rng_.range(-1.5f, 1.5f), 0.0f, rng_.range(-1.5f, 1.5f)};
    const Vec3 flat = horizontal(target - start);
    const float dist = length(flat);
    if (dist < eg.throwMin || dist > eg.throwMax) return false;
    // Lobbed arc (40 deg): required speed for distance and height difference.
    const float angle = degToRad(40.0f);
    const float height = target.y - start.y;
    const float grav = values_->handGrenade.gravity;
    const float denom = 2.0f * std::cos(angle) * std::cos(angle) * (dist * std::tan(angle) - height);
    if (denom <= 0.01f) return false;
    const float speed = std::sqrt(grav * dist * dist / denom);
    if (speed > 30.0f) return false;
    Grenade gr;
    gr.pos = start;
    gr.vel = flat * (speed * std::cos(angle) / dist) + Vec3{0.0f, speed * std::sin(angle), 0.0f};
    gr.kind = GRENADE_FRAG;
    gr.fuse = eg.fuse;
    gr.fromEnemy = true;
    gr.owner = -1;
    gr.ownerEnemy = s_.soldiers[index].type;
    s_.grenades.push_back(gr);
    intern.grenadeCooldown = eg.cooldown;
    enemyGrenadeTimer_ = 0.0f;
    g.throwRatio = 1.0f; // M5b: visible wind-up/follow-through
    emit(EventKind::GrenadeThrow, start);
    return true;
}

// ---------------------------------------------------------------------------
// New enemies (24.11.2026, PLAN.md section 6): Juggernaut, Infiltrator, Grenadier, Sniper
// ---------------------------------------------------------------------------

float Game::enemySightRange(EnemyType type) const {
    if (type == EnemyType::Sniper) return values_->sniperEnemy.sightRange;
    if (type == EnemyType::CommanderVex) return values_->commanderVex.sightRange;
    return values_->soldier.sightRange;
}

bool Game::enemyBlinded(std::size_t index) const {
    return s_.soldiers[index].blinded > 0.0f && soldiers_[index].flashlightTime <= 0.0f;
}

bool Game::turnEnemyToward(std::size_t index, Vec3 target, float degPerSec) {
    Figure& f = s_.soldiers[index].figure;
    const float diff = angleDiff(f.yaw, yawTo(f.pos, target));
    const float turn = degToRad(degPerSec) * DT;
    f.yaw += std::clamp(diff, -turn, turn);
    return std::fabs(diff) <= 0.25f;
}

// Sniper and Grenadier when the player gets too close: straight away, else diagonally left or right.
bool Game::backAway(std::size_t index, float distance) {
    if (enemiesStandStill_) return false; // test enemies stand still (and aim from there)
    SoldierInternal& intern = soldiers_[index];
    const Vec3 pos = s_.soldiers[index].figure.pos;
    Vec3 away = horizontal(pos - intern.lastPos);
    away = length(away) > 0.1f ? normalized(away) : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 side{-away.z, 0.0f, away.x};
    const Vec3 dirs[3] = {away, normalized(away + side), normalized(away - side)};
    const float now = horizontalDistance(pos, intern.lastPos);
    const bool sniper = s_.soldiers[index].type == EnemyType::Sniper;
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    for (const Vec3& r : dirs) {
        const auto spot = nav_.nearestPoint(pos + r * distance, 3.0f);
        if (!spot || horizontalDistance(*spot, intern.lastPos) < now + 2.0f) continue;
        if (sniper && inBuilding(*spot)) continue; // Sniper does not retreat into a building
        if (state.hasIsolated() && state.nearIsolatedDowned(*spot, DOWNED_STOP_MIN) >= 0) continue;
        setMoveTarget(index, *spot, true);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Advance all enemies one tick
// ---------------------------------------------------------------------------

void Game::tickEnemyStatus(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    f.flinch = std::max(f.flinch - DT / 0.25f, 0.0f);
    intern.alert = std::max(intern.alert - DT, 0.0f);
    intern.sentryAggro = std::max(intern.sentryAggro - DT, 0.0f);
    intern.sentryHitFxCooldown = std::max(intern.sentryHitFxCooldown - DT, 0.0f);
    intern.grenadeCooldown = std::max(intern.grenadeCooldown - DT, 0.0f);
    g.blinded = std::max(g.blinded - DT, 0.0f);
    g.throwRatio = std::max(g.throwRatio - DT / 0.55f, 0.0f);
    intern.staggerTimer = std::max(intern.staggerTimer - DT, 0.0f);
    g.staggered = intern.staggerTimer > 0.0f;
    const bool wasCryo = intern.cryoTimer > 0.0f;
    intern.cryoTimer = std::max(intern.cryoTimer - DT, 0.0f);
    g.cryoSlow = intern.cryoTimer;
    if (wasCryo && intern.cryoTimer <= 0.0f) intern.aiTimer = 0.0f; // immediately restore normal move speed
    if (intern.cryoTimer > 0.0f) {
        // Cryo chill slows weapon cycling and burst cadence across all enemy types.
        const float slowFrac = 1.0f - std::clamp(values_->cryoGrenade.fireRateFactor, 0.1f, 1.0f);
        if (intern.shotTimer > 0.0f) intern.shotTimer += DT * slowFrac;
        if (intern.pause > 0.0f) intern.pause += DT * slowFrac;
    }
    intern.empDisruptTimer = std::max(intern.empDisruptTimer - DT, 0.0f);
    g.empDisrupted = intern.empDisruptTimer;
    if (s_.overdrive.midWaveEvent == MidWaveEvent::TurboFever && g.type != EnemyType::CommanderVex) {
        const float extraDt = DT * std::max(values_->overdrive.turboSpeedFactor - 1.0f, 0.0f);
        intern.shotTimer -= extraDt;
        intern.aiTimer -= extraDt;
        intern.pause = std::max(intern.pause - extraDt, 0.0f);
        intern.reaction = std::max(intern.reaction - extraDt, 0.0f);
    }
    if (g.type == EnemyType::Shieldbearer) {
        const float openTarget = (intern.staggerTimer > 0.0f || (g.blinded > 0.25f && intern.flashlightTime <= 0.0f)) ? 1.0f : 0.0f;
        g.shieldOpen = approach(g.shieldOpen, openTarget, (openTarget > g.shieldOpen ? 8.0f : 3.0f) * DT);
    } else if (g.type == EnemyType::Phantom) {
        intern.teleportCooldown = std::max(intern.teleportCooldown - DT, 0.0f);
        g.teleportEffect = std::max(g.teleportEffect - DT / 0.45f, 0.0f);
    } else if (g.type == EnemyType::Technician) {
        g.shieldFieldActive = g.droneActive;
        if (g.droneActive && g.health < intern.maxHealth) {
            g.health = std::min(g.health + values_->technician.droneRegenPerSec * DT, intern.maxHealth);
        }
    }
}

bool Game::checkEnemyFlashlightFrom(Vec3 playerEye, Vec3 look, Vec3 enemyHead) const {
    const PerceptionValues& pv = values_->perception;
    const float d = length(enemyHead - playerEye);
    return d < pv.flashlightRange && d > 0.1f &&
           dot(look, (enemyHead - playerEye) * (1.0f / d)) > std::cos(degToRad(pv.flashlightAngle)) &&
           lineOfSightClear(playerEye, enemyHead);
}

void Game::updateEnemyFlashlight(std::size_t index, bool lit) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (lit) {
        intern.flashlightTime += DT;
        if (intern.flashlightTime < values_->perception.flashlightMax) g.blinded = std::max(g.blinded, 2.0f * DT);
    } else {
        intern.flashlightTime = std::max(intern.flashlightTime - 0.5f * DT, 0.0f);
    }
}

bool Game::stepEnemySightAndCombat(std::size_t index, bool sees, float distance, int coopTargetSlot) {
    const PlayerState& p = s_.player;
    const PerceptionValues& pv = values_->perception;
    const SoldierValues& sv = values_->soldier;
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;

    intern.sees = sees;
    if (intern.sees) {
        intern.withoutSight = 0.0f;
        intern.sinceDirectSight = 0.0f;
        intern.lastPos = p.pos;
        if (intern.ai == Ai::Combat) {
            intern.lastPos = p.pos;
            intern.detection = 1.0f;
            if (coopTargetSlot >= 0 && distance < 8.0f && (p.health < 0.7f * p.healthMax || p.downed)) {
                intern.lastThreatened[static_cast<std::size_t>(coopTargetSlot)] = 0.0f;
            }
        } else {
            float duration = lerp(pv.detectClose, pv.detectDistant,
                                 std::clamp((distance - 10.0f) / std::max(sv.sightRange - 10.0f, 1.0f), 0.0f, 1.0f));
            if (p.crouchRatio > 0.5f) duration *= pv.detectCrouched;
            if (length(horizontal(p.moving)) < 0.5f) duration *= pv.detectStill;
            if (s_.weapon.laserOn) duration /= pv.laserFactor;
            if (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive) {
                duration *= values_->waveRisk.aggressiveReactionFactor;
            }
            intern.detection += DT / std::max(duration, 0.01f);
            if (intern.detection >= 1.0f) startCombat(index, true);
        }
    } else {
        intern.withoutSight += DT;
        intern.sinceDirectSight += DT;
        if (intern.ai != Ai::Combat) intern.detection = std::max(intern.detection - 0.4f * DT, 0.0f);
    }

    resolveJam(index, distance);
    if (ksTurretEnemyStep(index, sees, distance)) return sees;
    if (ksK9EnemyStep(index, sees, distance)) return sees;
    intern.aiTimer -= DT;
    if (intern.aiTimer <= 0.0f) thinkEnemy(index);
    if (intern.ai == Ai::Combat) {
        enemyCombat(index, distance);
    } else {
        f.aim = approach(f.aim, 0.0f, 3.0f * DT);
        f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
        if (g.type == EnemyType::Sniper) sniperLooksAtSpot(index);
    }
    return sees;
}

void Game::moveEnemies() {
    const PlayerState& p = s_.player;
    const PerceptionValues& pv = values_->perception;
    clearEnemies();
    hearSounds();
    enemyGrenadeTimer_ += DT;

    // Player's flashlight: blinds enemies in the light cone at short range (off during EMP).
    const bool lampOn = weapon_.flashlight && !p.dead && p.empRemaining <= 0.0f;
    const Vec3 look = lookDirection(p.yaw + p.recoilYaw, p.pitch + p.recoilPitch);

    bool anyoneSees = false;
    const std::size_t count = s_.soldiers.size();
    for (std::size_t i = 0; i < count; ++i) {
        SoldierState& g = s_.soldiers[i];
        SoldierInternal& intern = soldiers_[i];
        if (intern.free) continue;
        g.hitFlash = std::max(g.hitFlash - DT / 0.12f, 0.0f);
        if (!g.alive) continue;
        tickEnemyStatus(i);

        // Incendiary ammo: target keeps burning and loses more health.
        if (intern.burnRem > 0.0f) {
            const float dmg = intern.burnDamage * std::min(DT, intern.burnRem);
            intern.burnRem = std::max(intern.burnRem - DT, 0.0f);
            g.burning = intern.burnRem;
            const SourceScope src(source_, intern.burnSource);
            damageSoldier(i, dmg, static_cast<int>(BodyPartKind::Chest), g.figure.pos + Vec3{0.0f, 1.2f, 0.0f}, Vec3{},
                          HitKind::Burn);
            if (!g.alive) continue;
        }

        // Flashlight
        const bool lit = lampOn && checkEnemyFlashlightFrom(eye(), look, enemyEye(i));
        updateEnemyFlashlight(i, lit);

        // Sight, detection, decision, and combat
        float distance = 0.0f;
        const bool sees = enemySeesPlayer(i, &distance);
        if (stepEnemySightAndCombat(i, sees, distance, -1)) anyoneSees = true;
    }

    // Long without contact: everyone learns where the player is (nobody hides forever).
    withoutContact_ = anyoneSees || p.dead ? 0.0f : withoutContact_ + DT;
    if (withoutContact_ > pv.contactDelay) {
        withoutContact_ = 0.0f;
        for (std::size_t i = 0; i < count; ++i) {
            if (!s_.soldiers[i].alive || soldiers_[i].free) continue;
            SoldierInternal& intern = soldiers_[i];
            if (intern.targetSentryId != 0) continue;
            intern.lastPos = p.pos;
            if (intern.ai != Ai::Combat) {
                intern.ai = Ai::Investigate;
                intern.investigateRem = values_->behavior.searchAfterContact;
            }
            moveToContact(i, p.pos, true);
        }
    }

    // Navigation: the player is an obstacle that enemies walk around.
    nav_.setObstacle(p.pos, p.moving, !p.dead);
    nav_.step(DT);
    if (navVex_.ready()) {
        navVex_.setObstacle(p.pos, p.moving, !p.dead);
        navVex_.step(DT);
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (s_.soldiers[i].alive && !soldiers_[i].free && soldiers_[i].agent >= 0) moveEnemyFigure(i);
    }
    updateVexWorld();
}

bool Game::visibleFromPlayer(Vec3 point) const {
    return lineOfSightClear(eye(), point);
}

bool Game::enemyInCombat(int index) const {
    if (index < 0 || index >= static_cast<int>(soldiers_.size())) return false;
    return soldiers_[static_cast<std::size_t>(index)].ai == Ai::Combat;
}

bool Game::enemyInCover(int index) const {
    if (index < 0 || index >= static_cast<int>(soldiers_.size())) return false;
    const SoldierInternal& intern = soldiers_[static_cast<std::size_t>(index)];
    if (intern.cover < 0) return false;
    const Vec3 pos = s_.soldiers[static_cast<std::size_t>(index)].figure.pos;
    return horizontalDistance(pos, covers_[static_cast<std::size_t>(intern.cover)].pos) < 0.8f ||
           horizontalDistance(pos, intern.peekPos) < 0.8f;
}

bool Game::enemyMoving(int index) const {
    if (index < 0 || index >= static_cast<int>(soldiers_.size())) return false;
    const SoldierInternal& intern = soldiers_[static_cast<std::size_t>(index)];
    return !intern.free && intern.agent >= 0 && navForSoldier(static_cast<std::size_t>(index)).isMoving(intern.agent);
}

} // namespace milly
