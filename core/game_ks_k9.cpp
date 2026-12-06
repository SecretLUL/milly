// K9 Unit killstreak (12 kills): deploys 3 friendly tactical K9 dogs for 30 s.
// Autonomous navmesh hunting AI, lethal melee bite (KillSource::Killstreak so kills never build streak),
// can be damaged/killed by enemies, and syncs compactly over Co-op PacketFieldKsWorld bit 4.
#include "core/game.h"

#include "core/figures.h"
#include "core/game_helpers.h"
#include "core/net_bytes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace net_bytes;
using namespace game_helpers;

namespace {

constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr float K9_CENTER_Y = 0.48f;
constexpr float K9_TURN_SPEED_RAD = 11.0f; // agile canine turning (~630 deg/s)

Vec3 k9Center(const FriendlyK9& dog) {
    return dog.pos + Vec3{0.0f, K9_CENTER_Y, 0.0f};
}

Vec3 lateralVec(Vec3 dir) {
    Vec3 s = cross(dir, UP);
    if (length(s) < 1.0e-4f) s = Vec3{1.0f, 0.0f, 0.0f};
    return normalized(s);
}

float wrapAngle2Pi(float a) {
    constexpr float TWO_PI = 2.0f * PI;
    a = std::fmod(a, TWO_PI);
    if (a < 0.0f) a += TWO_PI;
    return a;
}

} // namespace

struct KsK9Logic {
    static PlayerState* playerOf(Game& g, int slot) {
        if (!g.coopActive_) return slot == 0 ? &g.s_.player : nullptr;
        if (slot < 0 || slot >= MAX_COOP_PLAYERS) return nullptr;
        Game::PlayerSlot& sl = g.slots_[static_cast<std::size_t>(slot)];
        return sl.occupied ? &sl.player : nullptr;
    }

    static std::uint16_t nextId(Game& g) {
        std::uint16_t id = g.ksK9World_.nextId++;
        if (g.ksK9World_.nextId == 0) g.ksK9World_.nextId = 1;
        return id == 0 ? nextId(g) : id;
    }

    static KsK9Internal& dogInternal(Game& g, std::uint16_t id) {
        for (KsK9Internal& di : g.ksK9World_.dogs) {
            if (di.id == id) return di;
        }
        g.ksK9World_.dogs.push_back({});
        g.ksK9World_.dogs.back().id = id;
        return g.ksK9World_.dogs.back();
    }

    static void forgetDog(Game& g, std::uint16_t id) {
        std::erase_if(g.ksK9World_.dogs, [id](const KsK9Internal& di) { return di.id == id; });
    }

    static bool clearSight(const Game& g, Vec3 a, Vec3 b) {
        const Vec3 d = b - a;
        const float l = length(d);
        if (l < 0.05f) return true;
        const RayHit t = g.physics_.raycast(a, d * (1.0f / l), l, false);
        return !t.hit || t.distance >= l - 0.15f;
    }

    static Vec3 findSpawnSpot(Game& g, const PlayerState& owner, int idx, int count) {
        const float baseAngle = owner.yaw + (static_cast<float>(idx) - 0.5f * static_cast<float>(count - 1)) * 0.85f;
        const std::array<float, 3> radii = {2.1f, 3.0f, 1.3f};
        for (float r : radii) {
            const Vec3 wish = owner.pos + Vec3{std::sin(baseAngle) * r, 0.0f, std::cos(baseAngle) * r};
            if (g.nav_.ready()) {
                if (const auto pt = g.nav_.nearestPoint(wish, 3.0f, true)) {
                    if (horizontalDistance(*pt, owner.pos) <= 5.5f && std::fabs(pt->y - owner.pos.y) < 1.5f) {
                        return *pt;
                    }
                }
            } else {
                return wish;
            }
        }
        if (g.nav_.ready()) {
            if (const auto pt = g.nav_.nearestPoint(owner.pos, 4.0f, true)) return *pt;
        }
        return owner.pos;
    }

    static bool activate(Game& g) {
        if (!g.map_.waves) return false;
        const int ownerSlot = g.coopActive_ ? g.activePlayer_ : 0;
        const PlayerState* owner = playerOf(g, ownerSlot);
        if (!owner || owner->dead || owner->bledOut) return false;

        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const int count = std::clamp(cfg.count, 1, static_cast<int>(MAX_FRIENDLY_K9));
        KsK9World& world = g.s_.fieldKs.k9;

        // Enforce hard cap by evicting oldest dogs first so activation always succeeds.
        while (world.dogs.size() + static_cast<std::size_t>(count) > MAX_FRIENDLY_K9 && !world.dogs.empty()) {
            forgetDog(g, world.dogs.front().id);
            world.dogs.erase(world.dogs.begin());
        }

        for (int i = 0; i < count; ++i) {
            FriendlyK9 dog;
            dog.id = nextId(g);
            dog.owner = static_cast<std::int8_t>(ownerSlot);
            dog.pos = findSpawnSpot(g, *owner, i, count);
            dog.yaw = owner->yaw + (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 0.35f;
            dog.walkPhase = static_cast<float>(i) * 2.1f;
            dog.stride = 0.0f;
            dog.biteRatio = 0.0f;
            dog.hitFlash = 0.0f;
            dog.health = cfg.hp;
            dog.healthMax = cfg.hp;
            dog.remaining = cfg.duration;
            dog.targetEnemy = -1;
            world.dogs.push_back(dog);

            KsK9Internal& di = dogInternal(g, dog.id);
            di.guardAngle = (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 1.15f;
            di.barkTimer = g.rng_.range(1.2f, 2.8f);
            di.targetTimer = 0.0f;
            di.pathTimer = 0.0f;
            di.biteCooldown = 0.25f;
        }

        // Whistle + pack deployment bark (also triggers Co-op team killstreak notification).
        // Strictly grants 0 XP on activation.
        g.emit(EventKind::K9Bark, owner->pos + Vec3{0.0f, 1.3f, 0.0f}, 1.0f);
        g.events_.back().value = 1; // deploy whistle + friendly pack bark
        g.events_.back().player = static_cast<std::int8_t>(ownerSlot);
        return true;
    }

    static int pickTarget(Game& g, const FriendlyK9& dog, const PlayerState* owner) {
        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const float maxDist = std::max(cfg.searchRadius, 10.0f);

        // Count how many other friendly dogs already chase each enemy so the pack spreads out naturally.
        std::vector<int> claimed(g.s_.soldiers.size(), 0);
        for (const FriendlyK9& other : g.s_.fieldKs.k9.dogs) {
            if (other.id == dog.id || other.health <= 0.0f) continue;
            if (other.targetEnemy >= 0 && static_cast<std::size_t>(other.targetEnemy) < claimed.size()) {
                ++claimed[static_cast<std::size_t>(other.targetEnemy)];
            }
        }

        int bestIdx = -1;
        float bestScore = 1.0e9f;
        for (std::size_t i = 0; i < g.s_.soldiers.size(); ++i) {
            const SoldierState& e = g.s_.soldiers[i];
            if (!e.alive || e.dummy) continue;
            if (e.type == EnemyType::CommanderVex && g.s_.vex.active && g.s_.vex.landingActive) continue;

            const float dDog = length(e.figure.pos - dog.pos);
            if (dDog > maxDist) continue;
            const float dOwner = owner ? length(e.figure.pos - owner->pos) : dDog;

            // Lower score = higher priority: prioritize threats near the owner and close to the dog.
            float score = dDog * 0.65f + dOwner * 0.45f;
            if (dOwner < 12.0f) score -= 5.0f; // immediate threat to owner
            if (e.type == EnemyType::K9 || e.type == EnemyType::Bomber || e.type == EnemyType::Infiltrator) {
                score -= 3.0f; // intercept fast close-range threats first
            }
            if (static_cast<int>(i) == dog.targetEnemy) score -= 3.5f; // target stickiness
            // Spread pack across distinct regular enemies; allow gang-up on tough bosses.
            if (!isBossEnemy(e.type) && claimed[i] > 0) {
                score += static_cast<float>(claimed[i]) * 7.5f;
            }
            if (score < bestScore) {
                bestScore = score;
                bestIdx = static_cast<int>(i);
            }
        }
        return bestIdx;
    }

    static void moveDogAlongPath(Game& g, FriendlyK9& dog, KsK9Internal& di, Vec3 dest, float moveSpeed) {
        const float flatDist = horizontalDistance(dog.pos, dest);
        if (flatDist < 0.35f && std::fabs(dog.pos.y - dest.y) < 1.0f) {
            dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
            return;
        }

        const bool directClear =
            flatDist < 6.0f && std::fabs(dog.pos.y - dest.y) < 0.85f &&
            (!g.nav_.ready() || g.nav_.isLineClear(dog.pos, dest));

        Vec3 nextWaypoint = dest;
        if (!directClear && g.nav_.ready()) {
            di.pathTimer -= DT;
            const bool needRecompute =
                di.path.empty() || di.pathStep >= di.path.size() || di.pathTimer <= 0.0f ||
                horizontalDistance(di.pathTarget, dest) > 1.8f;
            if (needRecompute) {
                di.path = g.nav_.findPath(dog.pos, dest, true);
                di.pathStep = 0;
                di.pathTarget = dest;
                di.pathTimer = 0.32f;
                // Advance past start waypoint if already standing on it.
                while (di.pathStep + 1 < di.path.size() &&
                       horizontalDistance(dog.pos, di.path[di.pathStep]) < 0.45f) {
                    ++di.pathStep;
                }
            }
            while (di.pathStep + 1 < di.path.size() &&
                   horizontalDistance(dog.pos, di.path[di.pathStep]) < 0.55f) {
                ++di.pathStep;
            }
            if (di.pathStep < di.path.size()) {
                nextWaypoint = di.path[di.pathStep];
            }
        } else {
            di.path.clear();
            di.pathStep = 0;
        }

        const Vec3 delta = nextWaypoint - dog.pos;
        const Vec3 flat{delta.x, 0.0f, delta.z};
        const float flatL = length(flat);
        if (flatL < 1.0e-4f) {
            dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
            return;
        }

        const float step = std::min(moveSpeed * DT, flatL);
        const Vec3 dir = flat * (1.0f / flatL);
        Vec3 newPos = dog.pos + dir * step;

        // Vertical tracking along slopes/ramps/stairs and gentle snap to walkable surface.
        if (std::fabs(delta.y) > 0.02f) {
            const float yFrac = std::clamp(step / std::max(flatL, 0.01f), 0.0f, 1.0f);
            newPos.y = dog.pos.y + delta.y * yFrac;
        }
        if (g.nav_.ready()) {
            if (const auto snapped = g.nav_.nearestPoint(newPos, 1.2f, true)) {
                if (horizontalDistance(*snapped, newPos) < 0.85f && std::fabs(snapped->y - newPos.y) < 1.3f) {
                    newPos = *snapped;
                }
            }
        } else {
            const RayHit floor = g.physics_.raycast(newPos + Vec3{0.0f, 0.9f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 2.2f);
            if (floor.hit && floor.normal.y >= 0.7f) newPos.y = floor.pos.y;
        }

        // Light separation between friendly dogs so they don't stack on top of each other.
        for (const FriendlyK9& other : g.s_.fieldKs.k9.dogs) {
            if (other.id == dog.id || other.health <= 0.0f) continue;
            const Vec3 sep = horizontal(newPos - other.pos);
            const float d = length(sep);
            if (d > 1.0e-4f && d < 0.75f) {
                newPos = newPos + sep * ((0.75f - d) * 0.35f / d);
            }
        }

        const float moved = horizontalDistance(dog.pos, newPos);
        dog.pos = newPos;
        const float targetYaw = std::atan2(dir.x, dir.z);
        dog.yaw += std::clamp(angleDiff(dog.yaw, targetYaw), -K9_TURN_SPEED_RAD * DT, K9_TURN_SPEED_RAD * DT);
        dog.stride = approach(dog.stride, std::clamp(moved / std::max(moveSpeed * DT, 0.01f), 0.0f, 1.0f), 10.0f * DT);
        dog.walkPhase = wrapAngle2Pi(dog.walkPhase + moved * 3.4f);
    }

    static void biteEnemy(Game& g, FriendlyK9& dog, KsK9Internal& di, std::size_t enemyIdx) {
        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const SoldierState& e = g.s_.soldiers[enemyIdx];
        if (!e.alive || e.dummy) return;

        di.biteCooldown = cfg.biteCooldown;
        dog.biteRatio = 1.0f;
        const Vec3 hitPos = e.figure.pos + Vec3{0.0f, e.figure.quadruped ? 0.50f : 0.95f, 0.0f};
        const Vec3 dir = normalized(hitPos - k9Center(dog));

        // Emit friendly bite audio & VFX.
        g.emit(EventKind::K9Bite, hitPos, 1.0f);
        g.events_.back().value = 1; // friendly bite
        g.events_.back().player = dog.owner;

        // Strictly use KillSource::Killstreak + HitKind::Bullet so K9 kills NEVER build player killstreak progress
        // and display the K9 killstreak icon (not Knife) in the killfeed & XP chain.
        const Game::PlayerContextScope ctx(g, dog.owner);
        const Game::SourceScope src(g.source_, {KillSource::Killstreak, static_cast<int>(KillstreakKind::K9Unit)});
        g.damageSoldier(enemyIdx, cfg.biteDamage, static_cast<int>(BodyPartKind::Chest), hitPos,
                        dir * 160.0f, Game::HitKind::Bullet, false);
        g.showHit(enemyIdx, static_cast<int>(BodyPartKind::Chest), hitPos, dir * 160.0f, false, false);
        // Alert the bitten enemy if still alive.
        if (enemyIdx < g.s_.soldiers.size() && g.s_.soldiers[enemyIdx].alive) {
            g.soldiers_[enemyIdx].alert = std::max(g.soldiers_[enemyIdx].alert, 4.0f);
            if (g.s_.soldiers[enemyIdx].type == EnemyType::Shieldbearer) {
                g.soldiers_[enemyIdx].staggerTimer = std::max(g.soldiers_[enemyIdx].staggerTimer, 0.6f);
            }
        }
    }

    static void damageDog(Game& g, std::size_t dogIdx, float damage) {
        KsK9World& world = g.s_.fieldKs.k9;
        if (dogIdx >= world.dogs.size() || damage <= 0.0f) return;
        FriendlyK9& dog = world.dogs[dogIdx];
        if (dog.health <= 0.0f) return;
        dog.health = std::max(dog.health - damage, 0.0f);
        dog.hitFlash = 1.0f;
        if (dog.health <= 0.0f) {
            g.emit(EventKind::K9Whine, k9Center(dog), 1.0f);
            g.events_.back().value = 1; // friendly dog downed
            g.events_.back().player = dog.owner;
        }
    }

    static void worldTick(Game& g) {
        KsK9World& world = g.s_.fieldKs.k9;
        if (world.dogs.empty()) return;

        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const bool roundEnded = g.s_.waves.phase == WavePhase::End;

        for (std::size_t i = 0; i < world.dogs.size();) {
            FriendlyK9& dog = world.dogs[i];
            const PlayerState* owner = playerOf(g, dog.owner);
            dog.remaining -= DT;
            dog.biteRatio = approach(dog.biteRatio, 0.0f, 3.8f * DT);
            dog.hitFlash = approach(dog.hitFlash, 0.0f, 5.0f * DT);

            if (roundEnded || !owner || dog.health <= 0.0f || dog.remaining <= 0.0f) {
                forgetDog(g, dog.id);
                world.dogs.erase(world.dogs.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }

            KsK9Internal& di = dogInternal(g, dog.id);
            di.biteCooldown = std::max(di.biteCooldown - DT, 0.0f);
            di.targetTimer = std::max(di.targetTimer - DT, 0.0f);
            di.barkTimer = std::max(di.barkTimer - DT, 0.0f);

            // Validate current target or acquire best threat.
            bool targetValid = dog.targetEnemy >= 0 &&
                               static_cast<std::size_t>(dog.targetEnemy) < g.s_.soldiers.size() &&
                               g.s_.soldiers[static_cast<std::size_t>(dog.targetEnemy)].alive &&
                               !g.s_.soldiers[static_cast<std::size_t>(dog.targetEnemy)].dummy;
            if (!targetValid || di.targetTimer <= 0.0f) {
                dog.targetEnemy = static_cast<std::int16_t>(pickTarget(g, dog, owner));
                di.targetTimer = 0.45f;
                targetValid = dog.targetEnemy >= 0;
            }

            if (targetValid) {
                const std::size_t eIdx = static_cast<std::size_t>(dog.targetEnemy);
                const SoldierState& target = g.s_.soldiers[eIdx];
                const float dist = length(target.figure.pos - dog.pos);
                const float flatDist = horizontalDistance(target.figure.pos, dog.pos);
                const bool sameHeight = std::fabs(target.figure.pos.y - dog.pos.y) < 1.85f;
                const bool lunging = flatDist <= cfg.lungeRange && sameHeight &&
                                     clearSight(g, k9Center(dog), target.figure.pos + Vec3{0.0f, 0.7f, 0.0f});
                const float spd = lunging ? cfg.lungeSpeed : cfg.speed;

                // Occasional alert bark when locking onto or closing in on a hostile.
                if (di.barkTimer <= 0.0f && dist < 24.0f) {
                    di.barkTimer = g.rng_.range(3.2f, 5.5f);
                    g.emit(EventKind::K9Bark, k9Center(dog), 0.75f);
                    g.events_.back().value = 2; // friendly tactical bark
                    g.events_.back().player = dog.owner;
                }

                // Giant bosses (VEX) have a wider body radius.
                const float extraReach = target.type == EnemyType::CommanderVex ? 1.5f : 0.0f;
                if (sameHeight && dist <= cfg.biteRange + extraReach) {
                    const float targetYaw = yawTo(dog.pos, target.figure.pos);
                    dog.yaw += std::clamp(angleDiff(dog.yaw, targetYaw), -K9_TURN_SPEED_RAD * DT, K9_TURN_SPEED_RAD * DT);
                    dog.stride = approach(dog.stride, 0.25f, 8.0f * DT);
                    if (di.biteCooldown <= 0.0f) {
                        biteEnemy(g, dog, di, eIdx);
                    }
                } else {
                    moveDogAlongPath(g, dog, di, target.figure.pos, spd);
                }
            } else {
                // No living enemies: escort owner in a loose tactical guard formation.
                const float ang = owner->yaw + di.guardAngle;
                const Vec3 guardPos = owner->pos + Vec3{std::sin(ang) * 2.8f, 0.0f, std::cos(ang) * 2.8f};
                const float dGuard = horizontalDistance(dog.pos, guardPos);
                if (dGuard > 1.2f) {
                    const float trotSpeed = dGuard > 7.0f ? cfg.speed : cfg.speed * 0.62f;
                    moveDogAlongPath(g, dog, di, guardPos, trotSpeed);
                } else {
                    dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
                    dog.yaw += std::clamp(angleDiff(dog.yaw, owner->yaw), -5.0f * DT, 5.0f * DT);
                }
            }

            ++i;
        }
    }

    static int chooseDogTargetForEnemy(Game& g, std::size_t enemyId, bool seesPlayer, float playerDist,
                                       float& outDist) {
        outDist = 1.0e9f;
        const KsK9World& world = g.s_.fieldKs.k9;
        if (world.dogs.empty() || enemyId >= g.s_.soldiers.size()) return -1;
        const SoldierState& e = g.s_.soldiers[enemyId];
        if (!e.alive || e.dummy || e.type == EnemyType::CommanderVex || g.enemyBlinded(enemyId)) return -1;

        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const float maxRange = std::max(cfg.enemyRange, 10.0f);
        const Vec3 eEye = g.enemyEye(enemyId);

        int bestIdx = -1;
        float bestDist = 1.0e9f;
        for (std::size_t i = 0; i < world.dogs.size(); ++i) {
            const FriendlyK9& dog = world.dogs[i];
            if (dog.health <= 0.0f) continue;
            const Vec3 c = k9Center(dog);
            const float d = length(c - eEye);
            if (d > maxRange) continue;
            // Prioritize a dog actively attacking this enemy or right on top of it.
            const bool dogAttackingMe = dog.targetEnemy == static_cast<int>(enemyId) && d < 9.0f;
            if (!dogAttackingMe && seesPlayer && playerDist <= d * 1.1f) continue;
            if (!g.lineOfSightClear(eEye, c)) continue;
            if (d < bestDist) {
                bestDist = d;
                bestIdx = static_cast<int>(i);
            }
        }
        if (bestIdx < 0) return -1;
        outDist = bestDist;
        return bestIdx;
    }

    static bool enemyStep(Game& g, std::size_t enemyId, bool seesPlayer, float playerDist) {
        float dogDist = 1.0e9f;
        const int dogIdx = chooseDogTargetForEnemy(g, enemyId, seesPlayer, playerDist, dogDist);
        if (dogIdx < 0) return false;

        SoldierState& e = g.s_.soldiers[enemyId];
        Game::SoldierInternal& intern = g.soldiers_[enemyId];
        FriendlyK9& dog = g.s_.fieldKs.k9.dogs[static_cast<std::size_t>(dogIdx)];
        Figure& f = e.figure;
        const Values& wv = *g.values_;
        const K9KillstreakValues& cfg = wv.killstreaks.k9;
        const float hcFactor = g.s_.waves.hardcore ? wv.hardcore.enemyDamageFactor : 1.0f;

        // Keep moving or hold ground depending on enemy role.
        intern.aiTimer -= DT;
        if (intern.aiTimer <= 0.0f) {
            if (e.type == EnemyType::K9 || e.type == EnemyType::Infiltrator || e.type == EnemyType::Bomber) {
                if (dogDist > 1.8f) g.setMoveTarget(enemyId, dog.pos, true);
                else g.stopEnemy(enemyId);
            } else if (dogDist > 12.0f) {
                g.setMoveTarget(enemyId, dog.pos, false);
            } else {
                g.stopEnemy(enemyId);
            }
            intern.aiTimer = 0.35f;
        }

        if (intern.staggerTimer > 0.0f || g.enemyBlinded(enemyId)) return true;

        intern.pause = std::max(intern.pause - DT, 0.0f);
        intern.knifeCooldown = std::max(intern.knifeCooldown - DT, 0.0f);
        f.aim = approach(f.aim, 1.0f, 5.0f * DT);
        g.turnEnemyToward(enemyId, dog.pos, e.type == EnemyType::K9 ? wv.k9.turnSpeed : wv.soldier.turnSpeed);

        // Enemy K9 dogfight! Enemy K9 bites friendly K9 in melee.
        if (e.type == EnemyType::K9) {
            if (dogDist <= wv.k9.biteRange + 0.45f && intern.knifeCooldown <= 0.0f) {
                intern.knifeCooldown = wv.k9.biteCooldown;
                e.throwRatio = 1.0f;
                g.emit(EventKind::K9Bite, k9Center(dog), 0.9f);
                g.events_.back().value = 0;
                g.events_.back().player = -1;
                damageDog(g, static_cast<std::size_t>(dogIdx), wv.k9.biteDamage * hcFactor);
            }
            return true;
        }

        // Infiltrator / Phantom melee defense against dog at point-blank range.
        if ((e.type == EnemyType::Infiltrator || e.type == EnemyType::Phantom) && dogDist <= 2.4f &&
            intern.knifeCooldown <= 0.0f) {
            intern.knifeCooldown = 1.1f;
            e.throwRatio = 1.0f;
            const float meleeDmg = (e.type == EnemyType::Phantom ? wv.phantom.katanaDamage : wv.infiltrator.knifeDamage) * 0.7f;
            damageDog(g, static_cast<std::size_t>(dogIdx), meleeDmg * hcFactor);
            return true;
        }

        // Ranged enemies fire bursts at the friendly K9.
        if (intern.pause > 0.0f) return true;
        intern.shotTimer -= DT;
        if (intern.shotTimer > 0.0f) return true;

        const float fireRate = (e.type == EnemyType::Armored) ? wv.armored.fireRate
                               : (e.type == EnemyType::Juggernaut) ? wv.juggernaut.fireRate
                                                                   : wv.soldier.fireRate;
        intern.shotTimer = 60.0f / std::max(fireRate, 60.0f);

        const FigurePose pose = computePose(f);
        const Vec3 muzzle = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
        const Vec3 targetCenter = k9Center(dog);
        const Vec3 dir = normalized(targetCenter - muzzle);

        float dmg = wv.soldier.damage;
        EventKind sound = EventKind::EnemyShot;
        if (e.type == EnemyType::Rusher) {
            dmg = wv.rusher.damage * 2.5f;
            sound = EventKind::EnemyShotgun;
        } else if (e.type == EnemyType::Armored) {
            dmg = wv.armored.damage;
            sound = EventKind::EnemyMg;
        } else if (e.type == EnemyType::Juggernaut) {
            dmg = wv.juggernaut.damage;
            sound = EventKind::EnemyLmg;
        } else if (e.type == EnemyType::Sniper) {
            dmg = wv.sniperEnemy.damage;
            sound = EventKind::EnemySniper;
        } else if (e.type == EnemyType::Infiltrator) {
            dmg = wv.infiltrator.damage;
            sound = EventKind::EnemySmg;
        }
        dmg *= hcFactor;

        const float tRange = std::clamp((dogDist - 6.0f) / std::max(cfg.enemyRange - 6.0f, 1.0f), 0.0f, 1.0f);
        const float chance = lerp(cfg.enemyHitClose, cfg.enemyHitDistant, tRange) * g.ksJamPulseHitFactor(enemyId);
        Vec3 end = targetCenter;
        if (g.rng_.unit() < chance) {
            damageDog(g, static_cast<std::size_t>(dogIdx), dmg);
        } else {
            const Vec3 side = lateralVec(dir);
            const float off = g.rng_.range(0.35f, 0.9f) * (g.rng_.nextInt(2) == 0 ? 1.0f : -1.0f);
            const Vec3 missDir = normalized(targetCenter + side * off - muzzle);
            const RayHit wall = g.physics_.raycast(muzzle, missDir, 120.0f);
            end = wall.hit ? wall.pos : muzzle + missDir * 120.0f;
            if (wall.hit) g.emitImpact(EventKind::Impact, end, wall.normal, missDir, 0.5f, 0.0f);
        }
        g.s_.tracers.push_back({muzzle, end, 0.0f, false});
        g.emit(sound, muzzle, 0.9f);
        g.events_.back().player = -1;

        if (++intern.inBurst >= std::max(wv.soldier.burstCount, 2)) {
            intern.inBurst = 0;
            intern.pause = wv.soldier.burstPause * g.rng_.range(0.75f, 1.15f);
        }
        return true;
    }

    static void damageInExplosion(Game& g, Vec3 pos, float radius, float damage) {
        KsK9World& world = g.s_.fieldKs.k9;
        if (world.dogs.empty() || radius <= 0.0f || damage <= 0.0f) return;
        for (std::size_t i = 0; i < world.dogs.size(); ++i) {
            if (world.dogs[i].health <= 0.0f) continue;
            const Vec3 c = k9Center(world.dogs[i]);
            const float d = length(c - pos);
            if (d >= radius) continue;
            if (d > 0.35f) {
                const RayHit wall = g.physics_.raycast(pos, normalized(c - pos), d);
                if (wall.hit && wall.distance < d - 0.3f) continue;
            }
            const float frac = 1.0f - d / radius;
            damageDog(g, i, damage * frac * 0.65f);
        }
    }
};

// --- Game hooks -------------------------------------------------------------

bool Game::ksK9Activate(KillstreakKind kind, int /*slot*/) {
    if (kind != KillstreakKind::K9Unit) return false;
    return KsK9Logic::activate(*this);
}

void Game::ksK9WorldTick() {
    KsK9Logic::worldTick(*this);
}

bool Game::ksK9EnemyStep(std::size_t enemy, bool seesPlayer, float playerDist) {
    return KsK9Logic::enemyStep(*this, enemy, seesPlayer, playerDist);
}

void Game::ksK9DamageInExplosion(Vec3 pos, float radius, float damage) {
    KsK9Logic::damageInExplosion(*this, pos, radius, damage);
}

// --- Network serialization (PacketFieldKsWorld bit 4) -----------------------

bool hasKsK9World(const KsK9World& w) {
    return !w.dogs.empty();
}

void writeKsK9World(Writer& w, const KsK9World& world) {
    const std::size_t n = std::min(world.dogs.size(), MAX_FRIENDLY_K9);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const FriendlyK9& d = world.dogs[i];
        w.u16(d.id);
        w.i8(d.owner);
        w.pos16(d.pos);
        w.i16(packAngle16(d.yaw));
        const float phaseNorm = wrapAngle2Pi(d.walkPhase) / (2.0f * PI);
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(phaseNorm * 255.0f), 0l, 255l)));
        const std::uint8_t stride4 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(d.stride, 0.0f, 1.0f) * 15.0f), 0l, 15l));
        const std::uint8_t bite3 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(d.biteRatio, 0.0f, 1.0f) * 7.0f), 0l, 7l));
        const std::uint8_t flash1 = d.hitFlash > 0.15f ? 1u : 0u;
        w.u8(static_cast<std::uint8_t>((stride4 & 0x0Fu) | ((bite3 & 0x07u) << 4) | (flash1 << 7)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(d.health, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(d.healthMax, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(d.remaining, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
        const int tClamped = (d.targetEnemy >= 0 && d.targetEnemy <= 127) ? d.targetEnemy : -1;
        w.i8(static_cast<std::int8_t>(tClamped));
    }
}

bool readKsK9World(Reader& r, KsK9World& world) {
    world = KsK9World{};
    std::uint8_t n = 0;
    if (!r.u8(n) || n > MAX_FRIENDLY_K9) return false;
    world.dogs.resize(n);
    for (FriendlyK9& d : world.dogs) {
        std::int16_t yaw16 = 0;
        std::uint8_t phase8 = 0, animBits = 0, rem8 = 0;
        std::uint16_t hp10 = 0, hpMax10 = 0;
        std::int8_t target8 = -1;
        if (!r.u16(d.id) || !r.i8(d.owner) || !r.pos16(d.pos) || !r.i16(yaw16) || !r.u8(phase8) ||
            !r.u8(animBits) || !r.u16(hp10) || !r.u16(hpMax10) || !r.u8(rem8) || !r.i8(target8)) {
            return false;
        }
        d.yaw = unpackAngle16(yaw16);
        d.walkPhase = (static_cast<float>(phase8) / 255.0f) * (2.0f * PI);
        d.stride = static_cast<float>(animBits & 0x0Fu) / 15.0f;
        d.biteRatio = static_cast<float>((animBits >> 4) & 0x07u) / 7.0f;
        d.hitFlash = ((animBits >> 7) & 1u) ? 0.8f : 0.0f;
        d.health = static_cast<float>(hp10) * 0.1f;
        d.healthMax = static_cast<float>(hpMax10) * 0.1f;
        d.remaining = static_cast<float>(rem8) * 0.25f;
        d.targetEnemy = static_cast<std::int16_t>(target8);
    }
    return true;
}

} // namespace milly
