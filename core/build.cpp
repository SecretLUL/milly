#include "core/build.h"

#include "core/values.h"
#include "core/random.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace milly {

bool Build::empty() const {
    return count() == 0;
}

int Build::count() const {
    int n = 0;
    for (const std::string& t : part) n += t.empty() ? 0 : 1;
    return n;
}

std::string toText(const Build& build) {
    std::string text;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const std::string& id = build.part[static_cast<std::size_t>(i)];
        if (id.empty()) continue;
        if (!text.empty()) text += ',';
        text += slotId(static_cast<Slot>(i));
        text += '=';
        text += id;
    }
    if (build.smoke) {
        if (!text.empty()) text += ',';
        text += "tactical=smoke";
    }
    return text.empty() ? "-" : text;
}

Build buildFromText(const std::string& text) {
    Build build;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find(',', start);
        if (end == std::string::npos) end = text.size();
        const std::string entry = text.substr(start, end - start);
        const std::size_t eq = entry.find('=');
        if (eq != std::string::npos) {
            if (entry.substr(0, eq) == "tactical") {
                build.smoke = entry.substr(eq + 1) == "smoke";
            } else if (const std::optional<Slot> slot = slotFromId(entry.substr(0, eq))) {
                build.in(*slot) = entry.substr(eq + 1);
            }
        }
        start = end + 1;
    }
    return build;
}

const AttachmentValues* findAttachment(const Values& values, const std::string& id, WeaponClass weaponClass) {
    if (id.empty()) return nullptr;
    for (const AttachmentValues& a : values.attachments) {
        if (a.id == id && a.weaponClass == weaponClass) return &a;
    }
    return nullptr;
}

bool isAkimboBuild(const Values& values, const Build& build, WeaponClass weaponClass) {
    const AttachmentValues* conv = findAttachment(values, build.in(Slot::ConversionKit), weaponClass);
    return conv && conv->slot == Slot::ConversionKit && conv->akimbo;
}

bool isSlotBlockedByBuild(const Values& values, const Build& build, WeaponClass weaponClass, Slot slot) {
    return isAkimboBuild(values, build, weaponClass) && isSlotBlockedByAkimbo(slot);
}

int sanitize(Build& build, const Values& values, WeaponClass weaponClass) {
    int removed = 0;
    // Legacy alias: Pistol's Full-Auto Conversion was merged into the Carbine Kit.
    if (actsLike(weaponClass, WeaponClass::Pistol)) {
        for (int i = 0; i < SLOT_COUNT; ++i) {
            std::string& id = build.part[static_cast<std::size_t>(i)];
            if (id == "full_auto_conversion") id = "carbine_kit";
        }
    }
    // Pass 1: drop unknown / obsolete attachments (e.g. removed fire_mode_conversion) first
    // so freed target slots are available for slot migration in Pass 2.
    for (int i = 0; i < SLOT_COUNT; ++i) {
        std::string& id = build.part[static_cast<std::size_t>(i)];
        if (id.empty()) continue;
        if (!findAttachment(values, id, weaponClass)) {
            id.clear();
            ++removed;
        }
    }
    // Pass 2: migrate attachments that moved to another slot (e.g. full_auto_conversion
    // from Trigger to ConversionKit) if their new slot is still empty; otherwise drop them.
    for (int i = 0; i < SLOT_COUNT; ++i) {
        std::string& id = build.part[static_cast<std::size_t>(i)];
        if (id.empty()) continue;
        const AttachmentValues* a = findAttachment(values, id, weaponClass);
        if (!a) {
            id.clear();
            ++removed;
            continue;
        }
        if (a->slot != static_cast<Slot>(i)) {
            if (build.in(a->slot).empty()) {
                build.in(a->slot) = id;
                id.clear();
            } else {
                id.clear();
                ++removed;
            }
        }
    }
    // Pass 3: strip slots blocked by the active conversion kit (e.g., Akimbo blocks Optic, Underbarrel & Stock).
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const Slot slot = static_cast<Slot>(i);
        std::string& id = build.part[static_cast<std::size_t>(i)];
        if (id.empty()) continue;
        if (isSlotBlockedByBuild(values, build, weaponClass, slot)) {
            id.clear();
            ++removed;
        }
    }
    return removed;
}

std::vector<const AttachmentValues*> partsOf(const Values& values, const Build& build, WeaponClass weaponClass) {
    std::vector<const AttachmentValues*> parts;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const Slot slot = static_cast<Slot>(i);
        if (isSlotBlockedByBuild(values, build, weaponClass, slot)) continue;
        const AttachmentValues* a = findAttachment(values, build.part[static_cast<std::size_t>(i)], weaponClass);
        if (a && a->slot == slot) parts.push_back(a);
    }
    return parts;
}

std::vector<const AttachmentValues*> partsFor(const Values& values, WeaponClass weaponClass) {
    std::vector<const AttachmentValues*> parts;
    for (const AttachmentValues& a : values.attachments) {
        if (a.weaponClass == weaponClass) parts.push_back(&a);
    }
    return parts;
}

bool hasSlot(const Values& values, WeaponClass weaponClass, Slot slot) {
    for (const AttachmentValues& a : values.attachments) {
        if (a.weaponClass == weaponClass && a.slot == slot) return true;
    }
    return false;
}

WeaponValues computeWeapon(const Values& values, const Build& build, WeaponClass weaponClass) {
    WeaponValues w = values.baseWeapon(weaponClass);
    if (w.zoom > 2.0f) w.adsCameraKickFactor = 0.75f;
    float weight = w.weightKg;
    float magazine = static_cast<float>(w.magazine);

    for (const AttachmentValues* a : partsOf(values, build, weaponClass)) {
        // Fewer or more pellets per shot (e.g., slug instead of buckshot):
        // total damage across all pellets remains constant and is redistributed.
        if (a->pellets > 0 && a->pellets != w.pellets) {
            w.damage *= static_cast<float>(w.pellets) / static_cast<float>(a->pellets);
            w.pellets = a->pellets;
        }
        if (a->doubleSalvo) {
            w.doubleSalvo = true;
            w.pellets = std::max(2, w.pellets * 2);
        }
        w.damage *= 1.0f + a->damage;
        w.fireRate *= 1.0f + a->fireRate;
        w.rangeFull *= 1.0f + a->range;
        w.rangeMin *= 1.0f + a->range;
        w.recoilUp *= 1.0f + a->recoilUp;
        w.recoilSide *= 1.0f + a->recoilSide;
        w.hipSpread *= 1.0f + a->hipSpread;
        w.adsSpread *= 1.0f + a->adsSpread;
        w.adsTime *= 1.0f + a->adsTime;
        w.sprintToFire *= 1.0f + a->sprintToFire;
        w.moveSpeedFactor *= 1.0f + a->moveSpeed;
        w.adsMoveSpeedFactor *= 1.0f + a->adsMoveSpeed;
        w.slideSpeedFactor *= 1.0f + a->slideSpeed;
        w.reloadTime *= 1.0f + a->reloadTime;
        w.reloadEmpty *= 1.0f + a->reloadTime;
        w.loudness *= 1.0f + a->loudness;
        w.muzzleFlashFactor *= 1.0f + a->muzzleFlash;
        w.unarmoredDamageFactor *= 1.0f + a->damageUnarmored;
        w.armoredDamageFactor *= 1.0f + a->damageArmored;
        magazine *= 1.0f + a->magazine;
        w.penetration += a->penetration;
        weight += a->weightKg;
        w.drawTime *= 1.0f + a->drawTime;
        w.pelletSpread *= 1.0f + a->pelletSpread;
        w.sway *= 1.0f + a->sway;
        w.helmetPenetration = w.helmetPenetration || a->helmetPenetration;
        if (a->noPump) w.pumpAction = false;
        if (a->noSingleReload) w.singleReload = false;
        if (a->akimbo) w.akimbo = true;
        if (a->hasFireModeOverride) {
            w.fireModeList = a->fireModeList;
            w.fireModeCount = a->fireModeCount;
            w.fireModes = w.fireModeCount > 1;
            w.automatic = w.hasFireMode(FIRE_MODE_AUTO);
        } else if (a->semiAuto) {
            w.setFixedFireMode(FIRE_MODE_SEMI);
        } else if (a->forceBurst) {
            w.fireModeList = {FIRE_MODE_BURST, FIRE_MODE_SEMI, FIRE_MODE_SEMI};
            w.fireModeCount = 2;
            w.fireModes = true;
            w.automatic = false;
        }
        if (a->hasProjectileEffect) w.projectileEffect = a->projectileEffect;
        if (a->fixedExplosionRadius > 0.0f) w.explosionRadius += a->fixedExplosionRadius;
        w.explosionRadius *= 1.0f + a->explosionRadius;
        w.projectileSpeed *= 1.0f + a->projectileSpeed;
        w.projectileGravity = std::max(0.1f, w.projectileGravity * (1.0f + a->projectileGravity));
        if (a->projectileFuse > 0.0f) w.projectileFuse = a->projectileFuse;
        w.headFactor *= 1.0f + a->headFactor;
        w.fastShells = std::max(w.fastShells, a->fastShells);

        // An attached optic replaces any built-in optic (e.g., L115A3 8x scope);
        // its own zoom applies, including "no zoom" for a red dot.
        if (a->optic != OpticKind::None) {
            w.optic = a->optic;
            w.zoom = a->zoom;
            w.adsCameraKickFactor = 1.0f;
        }
        w.adsCameraKickFactor *= 1.0f + a->cameraKick;
        if (a->zoom > 0.0f) w.zoom = a->zoom;
        if (a->underbarrel != UnderbarrelKind::None) w.underbarrel = a->underbarrel;
        if (a->removeSuppressor) {
            w.suppressor = false;
            w.muzzleFlashFactor = std::max(w.muzzleFlashFactor, 1.0f);
        }
        w.suppressor = w.suppressor || a->suppressor;
        w.tracer = w.tracer && !a->noTracer;
        w.laser = w.laser || a->laser;
        w.flashlight = w.flashlight || a->flashlight;
        if (a->bipodRecoil != 0.0f) {
            w.bipod = true;
            w.bipodFactor *= 1.0f + a->bipodRecoil;
        }
        w.fastReloadFactor *= 1.0f + a->fastReload;
        w.burstFireRateFactor *= 1.0f + a->burstFireRate;
        if (a->burstCount > 0) w.burstCount = a->burstCount;
        if (a->forceBurst) w.forceBurst = true;
        if (a->burnDuration > 0.0f && a->burnDamagePerSec > 0.0f) {
            w.burnDamagePerSec += a->burnDamagePerSec;
            w.burnDuration = std::max(w.burnDuration, a->burnDuration);
        }
        w.fireZone = w.fireZone || a->fireZone;
    }

    w.magazine = std::max(1, static_cast<int>(std::lround(magazine)));
    if (w.akimbo) {
        w.reserveMags *= 2;
        w.optic = OpticKind::None;
        w.zoom = 0.0f;
        w.underbarrel = UnderbarrelKind::None;
        w.bipod = false;
        w.bipodFactor = 1.0f;
    }
    w.penetration = std::max(w.penetration, 0.0f);
    w.muzzleFlashFactor = std::max(w.muzzleFlashFactor, 0.0f);
    w.loudness = std::max(w.loudness, 0.0f);
    w.bipodFactor = std::max(w.bipodFactor, 0.0f);
    w.adsCameraKickFactor = std::clamp(w.adsCameraKickFactor, 0.2f, 2.0f);

    // Weight: every kg above base weight slows handling.
    w.totalWeight = std::max(weight, 0.1f);
    const float extra = w.totalWeight - values.baseWeapon(weaponClass).weightKg;
    const WeightValues& g = values.weight;
    w.adsTime *= std::max(1.0f + g.adsTimePerKg * extra, 0.3f);
    w.sprintToFire *= std::max(1.0f + g.sprintToFirePerKg * extra, 0.3f);
    w.moveSpeedFactor *= std::clamp(1.0f - g.moveSpeedPerKg * extra, 0.4f, 1.3f);
    w.adsMoveSpeedFactor = std::clamp(w.adsMoveSpeedFactor, 0.5f, 1.45f);
    w.slideSpeedFactor = std::clamp(w.slideSpeedFactor, 0.6f, 1.35f);
    w.adsTime = std::max(w.adsTime, 0.02f);
    w.drawTime = std::max(w.drawTime, 0.05f);
    if (w.pellets <= 1) w.pelletSpread = 0.0f;

    // Magnified optics narrow FOV while aiming and scale mouse sensitivity accordingly.
    if (w.zoom > 0.0f) {
        const float baseZoom = 1.0f / std::max(w.adsFov, 0.01f);
        w.adsSensitivity *= std::min(baseZoom / w.zoom, 1.0f);
        w.adsFov = 1.0f / w.zoom;
    }
    return w;
}

bool hasAdvantage(const AttachmentValues& a) {
    // Stats where HIGHER is better.
    if (a.damage > 0 || a.fireRate > 0 || a.range > 0 || a.moveSpeed > 0 || a.adsMoveSpeed > 0 || a.slideSpeed > 0 ||
        a.magazine > 0) {
        return true;
    }
    if (a.damageUnarmored > 0 || a.damageArmored > 0 || a.penetration > 0) return true;
    // Stats where LOWER is better.
    if (a.recoilUp < 0 || a.recoilSide < 0 || a.hipSpread < 0 || a.adsSpread < 0) return true;
    if (a.adsTime < 0 || a.sprintToFire < 0 || a.reloadTime < 0 || a.loudness < 0 || a.muzzleFlash < 0) return true;
    // Special behavior.
    if (a.optic != OpticKind::None || a.zoom > 0 || a.underbarrel != UnderbarrelKind::None) return true;
    if (a.suppressor || a.noTracer || a.laser || a.flashlight || a.fireModes ||
        (a.hasFireModeOverride && a.fireModeCount > 1)) {
        return true;
    }
    if (a.bipodRecoil < 0 || a.fastReload < 0 || a.burstFireRate > 0 || a.burstCount > 0 || a.forceBurst) return true;
    if (a.headFactor > 0 || a.projectileGravity < 0 || a.fireZone) return true;
    if (a.burnDuration > 0 && a.burnDamagePerSec > 0) return true;
    if (a.drawTime < 0 || a.pelletSpread != 0 || a.pellets > 0 || a.noPump) return true;
    if (a.fastShells > 0 && a.fastReload < 0) return true;
    if (a.sway < 0 || a.cameraKick < 0 || a.helmetPenetration) return true;
    if (a.explosionRadius > 0 || a.fixedExplosionRadius > 0 || a.projectileSpeed > 0 || a.noSingleReload ||
        a.hasProjectileEffect || a.akimbo) {
        return true;
    }
    return false;
}

Build generateRentalWeaponBuild(const Values& values, WeaponClass weaponClass, std::uint32_t seed) {
    Build build;
    Random rng(seed != 0u ? static_cast<std::uint64_t>(seed) : 0xA11CE5u);
    const std::vector<const AttachmentValues*> all = partsFor(values, weaponClass);
    if (all.empty()) return build;

    std::array<std::vector<const AttachmentValues*>, SLOT_COUNT> bySlot;
    for (const AttachmentValues* t : all) {
        const std::size_t s = static_cast<std::size_t>(t->slot);
        if (s < bySlot.size()) bySlot[s].push_back(t);
    }

    // Deterministically equip gameplay slots (conversion kit optional at 40%).
    for (int s = 0; s < SLOT_COUNT; ++s) {
        const Slot slot = static_cast<Slot>(s);
        const auto& list = bySlot[static_cast<std::size_t>(s)];
        if (list.empty()) continue;

        if (slot == Slot::Cosmetic) {
            // Prefer Animated / Reactive / Metallic skins for legendary flair.
            std::vector<const AttachmentValues*> topSkins;
            for (const AttachmentValues* t : list) {
                if (t->skinCategory == SkinCategory::Animated || t->skinCategory == SkinCategory::Reactive) {
                    topSkins.push_back(t);
                }
            }
            if (topSkins.empty()) {
                for (const AttachmentValues* t : list) {
                    if (t->skinCategory == SkinCategory::Metallic) topSkins.push_back(t);
                }
            }
            const auto& pool = topSkins.empty() ? list : topSkins;
            build.in(slot) = pool[rng.nextInt(static_cast<std::uint32_t>(pool.size()))]->id;
        } else if (slot == Slot::ConversionKit) {
            if (rng.nextInt(10) < 4) {
                build.in(slot) = list[rng.nextInt(static_cast<std::uint32_t>(list.size()))]->id;
            }
        } else {
            build.in(slot) = list[rng.nextInt(static_cast<std::uint32_t>(list.size()))]->id;
        }
    }

    sanitize(build, values, weaponClass);
    return build;
}

std::vector<WeaponStat> weaponStats(const WeaponValues& w) {
    std::vector<WeaponStat> k;
    auto add = [&k](const char* name, const char* unit, float value, float min, float max, bool higher,
                    int decimals) { k.push_back({name, unit, value, min, max, higher, decimals}); };
    const bool shotgun = actsLike(w.weaponClass, WeaponClass::Shotgun) || actsLike(w.weaponClass, WeaponClass::Aa12) ||
                         actsLike(w.weaponClass, WeaponClass::Browning725);
    const bool pistol = isPistol(w.weaponClass);
    const bool heavyPistol = actsLike(w.weaponClass, WeaponClass::Deagle) || actsLike(w.weaponClass, WeaponClass::Revolver);
    const bool sniper = actsLike(w.weaponClass, WeaponClass::Sniper) || actsLike(w.weaponClass, WeaponClass::Kar98k) ||
                        actsLike(w.weaponClass, WeaponClass::BarrettM82);
    const bool barrett = actsLike(w.weaponClass, WeaponClass::BarrettM82);
    const bool lmg = actsLike(w.weaponClass, WeaponClass::Lmg) || actsLike(w.weaponClass, WeaponClass::PkpPecheneg) ||
                     actsLike(w.weaponClass, WeaponClass::Mg4);
    const bool dmr = actsLike(w.weaponClass, WeaponClass::Dmr) || actsLike(w.weaponClass, WeaponClass::Mk14Ebr) ||
                     actsLike(w.weaponClass, WeaponClass::FnFal);
    const bool rpg = actsLike(w.weaponClass, WeaponClass::Rpg);
    const bool flame = actsLike(w.weaponClass, WeaponClass::Flamethrower);
    const bool launcher = actsLike(w.weaponClass, WeaponClass::GrenadeLauncher) || w.isProjectile;
    const bool browning725 = actsLike(w.weaponClass, WeaponClass::Browning725);
    add("Damage", "", w.damage * static_cast<float>(std::max(w.pellets, 1)), 0.0f,
        rpg ? 1500.0f
            : (w.doubleSalvo
                   ? 700.0f
                   : (browning725
                          ? 400.0f
                          : ((shotgun || launcher) ? 260.0f
                                                   : (barrett ? 260.0f
                                                              : (sniper ? 200.0f
                                                                        : ((dmr || heavyPistol) ? 140.0f : 75.0f)))))),
        true, 0);
    add("Fire Rate", "/min", w.akimbo ? 2.0f * w.fireRate : w.fireRate,
        (shotgun || sniper || launcher || dmr || heavyPistol) ? 0.0f : 180.0f,
        (shotgun || sniper || launcher) ? 450.0f
                                        : (dmr ? 950.0f
                                               : (heavyPistol ? (w.akimbo ? 1000.0f : 700.0f)
                                                              : (w.akimbo ? 3000.0f : 2000.0f))),
        true, 0);
    if (launcher) {
        add("Blast Radius", "m", w.explosionRadius, 0.0f, rpg ? 15.0f : 11.0f, true, 1);
        add("Projectile Speed", "m/s", w.projectileSpeed, 0.0f, 195.0f, true, 0);
    } else {
        const bool longRange = dmr || lmg || actsLike(w.weaponClass, WeaponClass::ScarH) ||
                               actsLike(w.weaponClass, WeaponClass::Shotgun) || actsLike(w.weaponClass, WeaponClass::Browning725);
        add("Range", "m", w.rangeFull, 0.0f,
            barrett ? 260.0f : (sniper ? 175.0f : (longRange ? 120.0f : 60.0f)), true, 0);
    }
    add("Vertical Recoil", "deg", w.recoilUp, 0.0f,
        (actsLike(w.weaponClass, WeaponClass::Browning725) || barrett)
            ? 20.0f
            : (rpg ? 18.0f : ((shotgun || sniper || launcher || heavyPistol) ? 15.0f : (dmr ? 7.0f : (lmg ? 5.0f : 4.5f)))),
        false, 2);
    add("Horizontal Recoil", "deg", w.recoilSide, 0.0f,
        (shotgun || sniper || launcher || heavyPistol) ? 4.5f : ((dmr || lmg) ? 2.8f : 2.3f), false, 2);
    add("Scope Camera Kick", "%", 100.0f * w.adsCameraKickFactor, 20.0f, 150.0f, false, 0);
    add("Hip Spread", "deg", w.hipSpread, 0.0f, sniper ? 10.0f : (dmr ? 6.0f : 4.5f), false, 2);
    add("ADS Time", "s", w.adsTime, 0.0f,
        barrett ? 1.65f
                : ((sniper || lmg || rpg) ? 1.25f
                                          : ((launcher || dmr || flame || actsLike(w.weaponClass, WeaponClass::Aa12)) ? 0.90f : 0.65f)),
        false, 3);
    add("Sprint to Fire", "s", w.sprintToFire, 0.0f,
        barrett ? 1.20f : ((sniper || lmg || rpg) ? 0.85f : 0.60f), false, 3);
    add("Move Speed", "%", 100.0f * w.moveSpeedFactor, (barrett || lmg) ? 60.0f : 72.0f, 135.0f, true, 0);
    add("ADS Move Speed", "%", 100.0f * w.adsMoveSpeedFactor, 50.0f, 150.0f, true, 0);
    add("Slide Speed", "%", 100.0f * w.slideSpeedFactor, 60.0f, 140.0f, true, 0);
    add("Reload Time", "s", w.reloadTime, 0.0f,
        actsLike(w.weaponClass, WeaponClass::Shotgun) ? 1.0f : ((lmg || flame) ? 8.0f : (barrett ? 6.0f : 4.5f)), false, 2);
    add("Magazine", "", static_cast<float>(w.magazine * (w.akimbo ? 2 : 1)), 0.0f,
        actsLike(w.weaponClass, WeaponClass::Browning725) ? 4.0f
        : (actsLike(w.weaponClass, WeaponClass::Shotgun) ? 12.0f
        : (actsLike(w.weaponClass, WeaponClass::Aa12) ? 24.0f
           : (launcher ? 12.0f
                       : (sniper ? 24.0f : (dmr ? 60.0f : ((lmg || flame) ? 220.0f : (w.akimbo ? 160.0f : 80.0f))))))),
        true, 0);
    add("Loudness", "%", 100.0f * w.loudness, 0.0f,
        barrett ? 360.0f
                : ((sniper || lmg || heavyPistol || rpg || actsLike(w.weaponClass, WeaponClass::Browning725)) ? 260.0f : 185.0f),
        false, 0);
    if (!launcher) add("Penetration", "cm", 100.0f * w.penetration, 0.0f, barrett ? 90.0f : 50.0f, true, 0);
    add("Vs. Unarmored", "%", 100.0f * w.unarmoredDamageFactor, 50.0f, 150.0f, true, 0);
    add("Vs. Armored", "%", 100.0f * w.armoredDamageFactor, 50.0f, (rpg || barrett) ? 340.0f : 280.0f, true, 0);
    add("Zoom", "x", w.zoom > 0.0f ? w.zoom : 1.0f / std::max(w.adsFov, 0.01f), 1.0f, 8.0f, true, 1);
    add("Draw Time", "s", w.drawTime, 0.0f, 1.4f, false, 2);
    if (sniper || w.sway > 0.0f) add("Scope Sway", "deg", w.sway, 0.0f, 1.4f, false, 2);
    add("Weight", "kg", w.totalWeight, pistol ? 0.0f : 0.8f,
        pistol ? 5.5f : (barrett ? 20.0f : (lmg ? 18.0f : (sniper ? 13.0f : ((rpg || flame) ? 12.0f : 10.5f)))),
        false, 2);
    return k;
}

std::array<CoreBar, CORE_BAR_COUNT> coreBars(const WeaponValues& w) {
    // x / (x + half): approaches 1 asymptotically without saturating.
    auto saturate = [](float x, float half) { return x <= 0.0f ? 0.0f : x / (x + half); };
    auto norm = [](float x, float from, float to) { return std::clamp((x - from) / (to - from), 0.0f, 1.0f); };

    std::array<CoreBar, CORE_BAR_COUNT> b{};
    const int pellets = std::max(w.pellets, 1);
    const float damage = w.damage * static_cast<float>(pellets);
    b[0] = {CoreBarKind::Damage, saturate(damage, 70.0f), damage, pellets, false};
    const float effectiveFireRate = w.akimbo ? 2.0f * w.fireRate : w.fireRate;
    b[1] = {CoreBarKind::FireRate, saturate(effectiveFireRate, 500.0f), effectiveFireRate, 1, false};
    // Projectile weapons have no damage falloff: their "Range" is projectile speed.
    if (w.isProjectile) b[2] = {CoreBarKind::Range, saturate(w.projectileSpeed, 70.0f), w.projectileSpeed, 1, true};
    else b[2] = {CoreBarKind::Range, saturate(w.rangeFull, 35.0f), w.rangeFull, 1, false};

    // Control: everything that pulls shots off target (recoil, spread, sway, scope camera kick). Lower is better.
    const float instability = w.recoilUp + 0.7f * w.recoilSide + 0.35f * w.hipSpread + w.adsSpread +
                              0.8f * w.sway + 0.1f * w.pelletSpread +
                              0.55f * w.cameraKick * w.adsCameraKickFactor;
    const float control = 1.0f / (1.0f + std::max(instability, 0.0f) / 6.0f);
    b[3] = {CoreBarKind::Control, control, 100.0f * control, 1, false};

    // Mobility: movement speed (walk, ADS, slide).
    const float mobility = std::clamp(0.60f * norm(w.moveSpeedFactor, 0.70f, 1.20f) + 0.25f * norm(w.adsMoveSpeedFactor, 0.6f, 1.4f) +
                                          0.15f * norm(w.slideSpeedFactor, 0.6f, 1.4f),
                                      0.03f, 1.0f);
    b[4] = {CoreBarKind::Mobility, mobility, 100.0f * mobility, 1, false};

    // Handling: how quickly the weapon is ready (ADS, sprint-to-fire, draw, reload).
    const float reload = w.singleReload ? 4.0f * w.reloadTime : w.reloadTime;
    const float handling = std::clamp(1.0f - (0.40f * norm(w.adsTime, 0.08f, 0.60f) + 0.20f * norm(w.sprintToFire, 0.06f, 0.50f) +
                                              0.15f * norm(w.drawTime, 0.25f, 1.0f) + 0.25f * norm(reload, 1.0f, 5.5f)),
                                      0.03f, 1.0f);
    b[5] = {CoreBarKind::Handling, handling, 100.0f * handling, 1, false};
    return b;
}

std::vector<ExtraStatChange> extraStatChanges(const WeaponValues& v, const WeaponValues& n) {
    std::vector<ExtraStatChange> list;
    auto num = [&list](const char* id, float before, float after, const char* unit, int decimals, int dir) {
        const float threshold = 0.5f * std::pow(10.0f, -static_cast<float>(decimals));
        if (std::fabs(after - before) < threshold) return;
        list.push_back({id, false, before, after, unit, decimals, after > before ? dir : -dir});
    };
    auto toggle = [&list](const char* id, bool before, bool after, int ratingWhenOn = 1) {
        if (before == after) return;
        list.push_back({id, true, before ? 1.0f : 0.0f, after ? 1.0f : 0.0f, "", 0, after ? ratingWhenOn : -ratingWhenOn});
    };
    auto zoomOf = [](const WeaponValues& w) { return w.zoom > 0.0f ? w.zoom : 1.0f / std::max(w.adsFov, 0.01f); };

    const int magBefore = v.magazine * (v.akimbo ? 2 : 1);
    const int magAfter = n.magazine * (n.akimbo ? 2 : 1);
    num("magazine", static_cast<float>(magBefore), static_cast<float>(magAfter), "", 0, 1);
    num("lautstaerke", 100.0f * v.loudness, 100.0f * n.loudness, "%", 0, -1);
    num("muendungsfeuer", 100.0f * v.muzzleFlashFactor, 100.0f * n.muzzleFlashFactor, "%", 0, -1);
    num("gegen_panzerung", 100.0f * v.armoredDamageFactor, 100.0f * n.armoredDamageFactor, "%", 0, 1);
    num("gegen_ungepanzerte", 100.0f * v.unarmoredDamageFactor, 100.0f * n.unarmoredDamageFactor, "%", 0, 1);
    num("headshot_mult", v.headFactor, n.headFactor, "x", 2, 1);
    num("durchschlag", 100.0f * v.penetration, 100.0f * n.penetration, "cm", 0, 1);
    num("explosionsradius", v.explosionRadius, n.explosionRadius, "m", 1, 1);
    num("zoom", zoomOf(v), zoomOf(n), "x", 1, 0);
    num("kugeln", static_cast<float>(std::max(v.pellets, 1)), static_cast<float>(std::max(n.pellets, 1)), "", 0, 0);
    num("brandschaden", v.burnDamagePerSec, n.burnDamagePerSec, "/s", 0, 1);
    num("bipod", 100.0f * v.bipodFactor, 100.0f * n.bipodFactor, "%", 0, -1);
    num("scope_camera_kick", 100.0f * v.adsCameraKickFactor, 100.0f * n.adsCameraKickFactor, "%", 0, -1);
    num("zweites_nachladen", 100.0f * v.fastReloadFactor, 100.0f * n.fastReloadFactor, "%", 0, -1);
    num("feuerstoss", 100.0f * v.burstFireRateFactor, 100.0f * n.burstFireRateFactor, "%", 0, 1);
    num("schnelle_patronen", static_cast<float>(v.fastShells), static_cast<float>(n.fastShells), "", 0, 1);

    if (v.optic != n.optic) {
        auto opticId = [](OpticKind o) -> const char* {
            switch (o) {
            case OpticKind::RedDot: return "optik_rotpunkt";
            case OpticKind::Holo: return "optik_holo";
            case OpticKind::Thermal: return "optik_waermebild";
            default: return nullptr;
            }
        };
        if (const char* added = opticId(n.optic)) toggle(added, false, true);
        else if (const char* removed = opticId(v.optic)) toggle(removed, true, false);
    }
    if (v.underbarrel != n.underbarrel) {
        auto underbarrelId = [](UnderbarrelKind u) -> const char* {
            switch (u) {
            case UnderbarrelKind::GrenadeLauncher: return "unterlauf_granatwerfer";
            case UnderbarrelKind::Shotgun: return "unterlauf_schrot";
            default: return nullptr;
            }
        };
        if (const char* added = underbarrelId(n.underbarrel)) toggle(added, false, true);
        else if (const char* removed = underbarrelId(v.underbarrel)) toggle(removed, true, false);
    }
    if (v.projectileEffect != n.projectileEffect) {
        auto effectId = [](ProjectileEffect p) -> const char* {
            switch (p) {
            case ProjectileEffect::ExplosiveBolt: return "explosive_bolt";
            case ProjectileEffect::FlashBolt: return "flash_bolt";
            case ProjectileEffect::SmokeBolt: return "smoke_bolt";
            default: return nullptr;
            }
        };
        if (const char* added = effectId(n.projectileEffect)) toggle(added, false, true);
        else if (const char* removed = effectId(v.projectileEffect)) toggle(removed, true, false);
    }
    toggle("laser", v.laser, n.laser);
    toggle("flashlight", v.flashlight, n.flashlight);
    toggle("feuermodi", v.fireModes, n.fireModes);
    toggle("keine_leuchtspur", !v.tracer, !n.tracer);
    toggle("helm_durchschlag", v.helmetPenetration, n.helmetPenetration);
    toggle("ohne_pumpe", !v.pumpAction, !n.pumpAction);
    toggle("trommel_nachladen", !v.singleReload, !n.singleReload);
    toggle("akimbo", v.akimbo, n.akimbo);
    toggle("double_salvo", v.doubleSalvo, n.doubleSalvo);
    return list;
}

PracticalStats computePracticalStats(const Values& values, const WeaponValues& w, float referenceDistance) {
    PracticalStats p;
    const float soldierHp = std::max(values.soldier.health, 1.0f);
    const float dist = std::max(referenceDistance, 0.0f);
    p.soldierHealth = soldierHp;
    p.referenceDistance = dist;

    const float pellets = static_cast<float>(std::max(w.pellets, 1));
    const float armorMult = std::max(w.unarmoredDamageFactor, 0.0f);

    auto falloffAt = [&](float d) {
        if (d <= w.rangeFull) return 1.0f;
        if (d >= w.rangeMin || w.rangeMin <= w.rangeFull) return w.minDamageFactor;
        const float t = (d - w.rangeFull) / (w.rangeMin - w.rangeFull);
        return 1.0f + (w.minDamageFactor - 1.0f) * t;
    };
    auto damageAt = [&](float d, bool head) {
        const float zone = head ? w.headFactor : w.bodyFactor;
        return std::max(0.0f, w.damage * pellets * zone * falloffAt(d) * armorMult);
    };
    auto hitsFor = [&](float dmgPerShot) {
        if (dmgPerShot <= 1.0e-4f) return 99;
        return std::max(1, static_cast<int>(std::ceil((soldierHp - 1.0e-4f) / dmgPerShot)));
    };

    const float farDist = std::max(w.rangeMin, w.rangeFull + 1.0f);
    p.damageClose = damageAt(0.0f, false);
    p.damageDistant = damageAt(farDist, false);
    p.headDamageClose = damageAt(0.0f, true);
    p.headDamageDistant = damageAt(farDist, true);

    p.bodyHitsClose = hitsFor(p.damageClose);
    p.bodyHitsDistant = hitsFor(p.damageDistant);
    p.headHitsClose = hitsFor(p.headDamageClose);
    p.headHitsDistant = hitsFor(p.headDamageDistant);
    p.bodyHits25m = hitsFor(damageAt(dist, false));
    p.headHits25m = hitsFor(damageAt(dist, true));

    const float reloadSingle =
        w.singleReload ? w.reloadTime * (w.fastShells > 0 ? w.fastReloadFactor : 1.0f) : w.reloadTime;
    float reloadFullEmpty = 0.0f;
    if (w.singleReload) {
        const int total = std::max(w.magazine, 1);
        const int fast = std::clamp(w.fastShells, 0, total);
        reloadFullEmpty = static_cast<float>(fast) * w.reloadTime * w.fastReloadFactor +
                          static_cast<float>(total - fast) * w.reloadTime + w.reloadEmpty;
    } else {
        reloadFullEmpty = w.reloadTime + w.reloadEmpty;
    }
    p.reloadTactical = std::max(reloadSingle, 0.0f);
    p.reloadEmpty = std::max(reloadFullEmpty, 0.0f);
    p.singleReload = w.singleReload;

    const float effectiveFireRate = w.akimbo ? 2.0f * w.fireRate : w.fireRate;
    const float shotInterval = 60.0f / std::max(effectiveFireRate, 1.0f);
    const float effectiveInterval = (w.magazine <= 1) ? std::max(shotInterval, p.reloadEmpty) : shotInterval;
    p.dps = p.damageClose / std::max(effectiveInterval, 1.0e-4f);

    const float flightTime = w.isProjectile ? (dist / std::max(w.projectileSpeed, 1.0f)) : 0.0f;
    p.ttkBody25m = static_cast<float>(std::max(0, p.bodyHits25m - 1)) * effectiveInterval + flightTime;
    p.ttkHead25m = static_cast<float>(std::max(0, p.headHits25m - 1)) * effectiveInterval + flightTime;

    p.magazine = std::max(w.magazine, 1) * (w.akimbo ? 2 : 1);
    p.weightKg = w.totalWeight > 0.0f ? w.totalWeight : w.weightKg;
    p.hearRangeMeters = std::max(0.0f, values.perception.hearRangeShot * w.loudness);
    return p;
}

// --- Loadout ----------------------------------------------------------------

Loadout loadoutWith(const Build& assaultRifle) {
    Loadout l;
    l.buildOf(WeaponClass::AssaultRifle) = assaultRifle;
    l.buildOf(WeaponClass::AssaultRifle).smoke = false;
    l.smoke = assaultRifle.smoke;
    l.tactical = assaultRifle.smoke ? TacticalKind::Smoke : TacticalKind::Flash;
    return l;
}

namespace {

std::string loadoutHeader(const Loadout& l) {
    std::string text = std::string("primary=") + weaponId(l.primary);
    if (l.secondary != WeaponClass::Pistol) text += std::string(";secondary=") + weaponId(l.secondary);
    if (l.special != WeaponClass::GrenadeLauncher) text += std::string(";special=") + weaponId(l.special);
    if (l.lethal != LethalKind::Frag) text += std::string(";lethal=") + lethalId(l.lethal);
    const TacticalKind tact = (l.tactical == TacticalKind::Flash && l.smoke) ? TacticalKind::Smoke : l.tactical;
    if (tact != TacticalKind::Flash) text += std::string(";tactical=") + tacticalId(tact);
    if (l.field != FieldUpgradeKind::AmmoBox) text += std::string(";field=") + fieldUpgradeId(l.field);
    std::string perks;
    for (const std::string& perk : l.perks) {
        if (perk.empty()) continue;
        perks += (perks.empty() ? "" : ",") + perk;
    }
    if (!perks.empty()) text += ";perks=" + perks;
    if (l.killstreaks != DEFAULT_KILLSTREAKS) {
        text += ";killstreaks=";
        for (int i = 0; i < KILLSTREAK_SLOTS; ++i) {
            if (i > 0) text += ',';
            text += killstreakId(l.killstreaks[static_cast<std::size_t>(i)]);
        }
    }
    return text;
}

void appendBuild(std::string& text, const Loadout& l, WeaponClass weaponClass) {
    Build build = l.builds[static_cast<std::size_t>(weaponClass)];
    build.smoke = false;
    if (build.empty()) return;
    text += ';';
    text += weaponId(weaponClass);
    text += ':';
    text += toText(build);
}

} // namespace

std::string toText(const Loadout& l) {
    std::string text = loadoutHeader(l);
    for (int i = 0; i < WEAPON_COUNT; ++i) appendBuild(text, l, static_cast<WeaponClass>(i));
    return text;
}

std::string toTextEquipped(const Loadout& l) {
    std::string text = loadoutHeader(l);
    appendBuild(text, l, l.primary);
    if (l.secondary != l.primary) appendBuild(text, l, l.secondary);
    if (l.special != l.primary && l.special != l.secondary) appendBuild(text, l, l.special);
    return text;
}

Loadout loadoutFromText(const std::string& text) {
    if (text.find(';') == std::string::npos && text.find(':') == std::string::npos &&
        text.rfind("primary=", 0) != 0 && text.rfind("secondary=", 0) != 0 && text.rfind("special=", 0) != 0 &&
        text.rfind("perks=", 0) != 0 && text.rfind("killstreaks=", 0) != 0) {
        return loadoutWith(buildFromText(text));
    }
    Loadout l;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(';', start);
        if (end == std::string::npos) end = text.size();
        const std::string part = text.substr(start, end - start);
        const std::size_t colon = part.find(':');
        const std::size_t eq = part.find('=');
        if (colon != std::string::npos && (eq == std::string::npos || colon < eq)) {
            if (const std::optional<WeaponClass> k = weaponFromId(part.substr(0, colon))) {
                Build build = buildFromText(part.substr(colon + 1));
                build.smoke = false;
                l.buildOf(*k) = build;
            }
        } else if (eq != std::string::npos) {
            const std::string name = part.substr(0, eq), val = part.substr(eq + 1);
            if (name == "primary") {
                if (const std::optional<WeaponClass> k = weaponFromId(val); k && isPrimaryWeapon(*k)) l.primary = *k;
            } else if (name == "secondary") {
                if (const std::optional<WeaponClass> k = weaponFromId(val); k && isSecondaryWeapon(*k)) l.secondary = *k;
            } else if (name == "special") {
                if (const std::optional<WeaponClass> k = weaponFromId(val); k && isSpecialWeapon(*k)) l.special = *k;
            } else if (name == "lethal") {
                if (const std::optional<LethalKind> lk = lethalFromId(val)) l.lethal = *lk;
            } else if (name == "tactical") {
                if (const std::optional<TacticalKind> tk = tacticalFromId(val)) {
                    l.tactical = *tk;
                    l.smoke = (*tk == TacticalKind::Smoke);
                } else {
                    l.smoke = val == "smoke";
                    l.tactical = l.smoke ? TacticalKind::Smoke : TacticalKind::Flash;
                }
            } else if (name == "field") {
                if (const std::optional<FieldUpgradeKind> fk = fieldUpgradeFromId(val)) l.field = *fk;
            } else if (name == "perks") {
                std::size_t a = 0;
                std::size_t slot = 0;
                while (a <= val.size() && slot < l.perks.size()) {
                    std::size_t e = val.find(',', a);
                    if (e == std::string::npos) e = val.size();
                    if (e > a) l.perks[slot++] = val.substr(a, e - a);
                    a = e + 1;
                }
            } else if (name == "killstreaks") {
                std::size_t a = 0;
                std::size_t slot = 0;
                while (a <= val.size() && slot < l.killstreaks.size()) {
                    std::size_t e = val.find(',', a);
                    if (e == std::string::npos) e = val.size();
                    if (e > a) {
                        if (const std::optional<KillstreakKind> ks = killstreakFromId(val.substr(a, e - a))) {
                            l.killstreaks[slot] = *ks;
                        }
                    }
                    ++slot;
                    a = e + 1;
                }
            }
        }
        start = end + 1;
    }
    return l;
}

int sanitize(Loadout& l, const Values& values) {
    int removed = 0;
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        removed += sanitize(l.builds[static_cast<std::size_t>(i)], values, static_cast<WeaponClass>(i));
        l.builds[static_cast<std::size_t>(i)].smoke = false;
    }
    removed += sortPerks(l.perks, values);
    removed += sortKillstreaks(l.killstreaks);
    if (!isPrimaryWeapon(l.primary)) l.primary = WeaponClass::AssaultRifle;
    if (!isSpecialWeapon(l.special)) l.special = WeaponClass::GrenadeLauncher;
    if (computePerkEffect(values, l).thirdWeaponSlot) {
        if (isSpecialWeapon(l.secondary)) {
            l.special = l.secondary;
            l.secondary = WeaponClass::Pistol;
        }
        if (!isPistol(l.secondary)) l.secondary = WeaponClass::Pistol;
    } else if (!isSecondaryWeapon(l.secondary)) {
        l.secondary = WeaponClass::Pistol;
    }
    if (l.tactical == TacticalKind::Flash && l.smoke) l.tactical = TacticalKind::Smoke;
    l.smoke = (l.tactical == TacticalKind::Smoke);
    return removed;
}

int weaponSlotCount(const Loadout& loadout, const Values& values) {
    return computePerkEffect(values, loadout).thirdWeaponSlot ? 3 : 2;
}

bool isInLoadout(const Loadout& loadout, const Values& values, WeaponClass weaponClass) {
    const int n = weaponSlotCount(loadout, values);
    for (int i = 0; i < n; ++i) {
        if (loadout.weaponInSlot(i) == weaponClass) return true;
    }
    return false;
}

bool perkFitsSlot(const Values& values, const std::string& id, int slot) {
    const PerkValues* p = findPerk(values, id);
    return p && slot >= 0 && slot < PERK_SLOTS && (p->slot == 0 || p->slot == slot + 1);
}

int sortKillstreaks(std::array<KillstreakKind, KILLSTREAK_SLOTS>& killstreaks) {
    int fixed = 0;
    std::array<bool, KILLSTREAK_COUNT> used{};
    std::array<bool, KILLSTREAK_SLOTS> valid{};
    for (int i = 0; i < KILLSTREAK_SLOTS; ++i) {
        const KillstreakKind kind = killstreaks[static_cast<std::size_t>(i)];
        const std::size_t idx = static_cast<std::size_t>(kind);
        if (isSelectableKillstreak(kind) && !used[idx]) {
            used[idx] = true;
            valid[static_cast<std::size_t>(i)] = true;
        } else {
            ++fixed;
        }
    }
    for (int i = 0; i < KILLSTREAK_SLOTS; ++i) {
        if (valid[static_cast<std::size_t>(i)]) continue;
        for (int k = 0; k < KILLSTREAK_COUNT; ++k) {
            const KillstreakKind candidate = static_cast<KillstreakKind>(k);
            if (isSelectableKillstreak(candidate) && !used[static_cast<std::size_t>(k)]) {
                killstreaks[static_cast<std::size_t>(i)] = candidate;
                used[static_cast<std::size_t>(k)] = true;
                break;
            }
        }
    }
    return fixed;
}

void setKillstreakSlot(Loadout& loadout, int slot, KillstreakKind kind) {
    if (slot < 0 || slot >= KILLSTREAK_SLOTS) return;
    if (!isSelectableKillstreak(kind)) return;
    const std::size_t target = static_cast<std::size_t>(slot);
    if (loadout.killstreaks[target] == kind) return;
    for (std::size_t i = 0; i < loadout.killstreaks.size(); ++i) {
        if (i != target && loadout.killstreaks[i] == kind) {
            loadout.killstreaks[i] = loadout.killstreaks[target];
            break;
        }
    }
    loadout.killstreaks[target] = kind;
}

int sortPerks(std::array<std::string, PERK_SLOTS>& list, const Values& values) {
    std::array<std::string, PERK_SLOTS> perks;
    int removed = 0;
    for (const std::string& id : list) {
        if (id.empty()) continue;
        const PerkValues* p = findPerk(values, id);
        if (!p) {
            ++removed;
            continue;
        }
        if (p->slot < 1) continue;
        std::string& dst = perks[static_cast<std::size_t>(std::min(p->slot, PERK_SLOTS) - 1)];
        if (dst.empty()) dst = id;
        else ++removed;
    }
    for (const std::string& id : list) {
        const PerkValues* p = findPerk(values, id);
        if (!p || p->slot >= 1) continue;
        bool placed = std::find(perks.begin(), perks.end(), id) != perks.end();
        if (placed) {
            ++removed;
            continue;
        }
        for (std::string& dst : perks) {
            if (!dst.empty()) continue;
            dst = id;
            placed = true;
            break;
        }
        if (!placed) ++removed;
    }
    list = perks;
    return removed;
}

PerkEffect computePerkEffect(const Values& values, const Loadout& l) {
    PerkEffect w;
    std::array<std::string, PERK_SLOTS> sorted = l.perks;
    sortPerks(sorted, values);
    for (const std::string& id : sorted) {
        const PerkValues* p = findPerk(values, id);
        if (!p) continue;
        w.reloadFactor *= 1.0f + p->reloadTime;
        w.sprintToFireFactor *= 1.0f + p->sprintToFire;
        w.plateFactor *= 1.0f + p->plateInsert;
        w.stepHearFactor *= 1.0f + p->stepHearRange;
        w.regenFactor *= 1.0f + p->regenDelay;
        w.lootFactor *= 1.0f + p->lootChance;
        w.reviveFactor *= 1.0f + p->reviveDuration;
        w.fragGrenades += p->fragGrenades;
        w.tacticalGrenades += p->tacticalGrenades;
        w.vestPlates += p->vestPlates;
        w.reserveMags += p->reserveMags;
        w.reserveShotgunShells += p->reserveShotgunShells;
        w.thirdWeaponSlot = w.thirdWeaponSlot || p->thirdWeaponSlot;
        w.reserveSpecial += p->reserveSpecial;
        for (int k = 0; k < WEAPON_COUNT; ++k) {
            w.reserveSpecialWeapon[static_cast<std::size_t>(k)] += p->reserveSpecialFor(static_cast<WeaponClass>(k));
        }
        // v4.0 Operation Fortress perks (10 new perks)
        w.sprintSpeedFactor *= 1.0f + p->sprintSpeed;
        w.slideSpeedFactor *= 1.0f + p->slideSpeed;
        w.adsMoveSpeedFactor *= 1.0f + p->adsMoveSpeed;
        w.swapTimeFactor *= 1.0f + p->swapTime;
        w.throwTimeFactor *= 1.0f + p->throwTime;
        w.repairCostFactor *= 1.0f + p->repairCost;
        w.structureHpFactor *= 1.0f + p->structureHp;
        w.cashBonusFactor *= 1.0f + p->cashBonus;
        w.killstreakDiscount += p->killstreakDiscount;
        w.shopStreakCostFactor *= 1.0f + p->shopStreakDiscount;
        w.k9HpFactor *= 1.0f + p->k9Hp;
        w.k9DamageFactor *= 1.0f + p->k9Damage;
        w.k9SpeedFactor *= 1.0f + p->k9Speed;
        w.explosiveDamageFactor *= 1.0f + p->explosiveDamage;
        w.killHeal += p->killHeal;
        w.headshotKillHeal += p->headshotKillHeal;
        w.explosiveResistFactor *= 1.0f + p->explosiveResist;
    }
    w.reloadFactor = std::max(w.reloadFactor, 0.05f);
    w.sprintToFireFactor = std::max(w.sprintToFireFactor, 0.05f);
    w.plateFactor = std::max(w.plateFactor, 0.05f);
    w.stepHearFactor = std::max(w.stepHearFactor, 0.0f);
    w.regenFactor = std::max(w.regenFactor, 0.0f);
    w.lootFactor = std::max(w.lootFactor, 0.0f);
    w.reviveFactor = std::max(w.reviveFactor, 0.05f);
    w.sprintSpeedFactor = std::max(w.sprintSpeedFactor, 0.5f);
    w.slideSpeedFactor = std::max(w.slideSpeedFactor, 0.5f);
    w.adsMoveSpeedFactor = std::max(w.adsMoveSpeedFactor, 0.5f);
    w.swapTimeFactor = std::max(w.swapTimeFactor, 0.15f);
    w.throwTimeFactor = std::max(w.throwTimeFactor, 0.15f);
    w.repairCostFactor = std::clamp(w.repairCostFactor, 0.1f, 2.0f);
    w.structureHpFactor = std::max(w.structureHpFactor, 0.25f);
    w.cashBonusFactor = std::max(w.cashBonusFactor, 0.25f);
    w.killstreakDiscount = std::max(w.killstreakDiscount, 0);
    w.shopStreakCostFactor = std::clamp(w.shopStreakCostFactor, 0.25f, 2.0f);
    w.k9HpFactor = std::max(w.k9HpFactor, 0.25f);
    w.k9DamageFactor = std::max(w.k9DamageFactor, 0.25f);
    w.k9SpeedFactor = std::max(w.k9SpeedFactor, 0.25f);
    w.explosiveDamageFactor = std::max(w.explosiveDamageFactor, 0.25f);
    w.killHeal = std::max(w.killHeal, 0.0f);
    w.headshotKillHeal = std::max(w.headshotKillHeal, 0.0f);
    w.explosiveResistFactor = std::clamp(w.explosiveResistFactor, 0.10f, 1.5f);
    return w;
}

// --- Saved Loadouts ---------------------------------------------------------

namespace {

int compactLoadoutSlots(BuildStore& store) {
    std::array<Loadout, LOADOUT_PRESET_SLOTS> newSlots{};
    std::array<bool, LOADOUT_PRESET_SLOTS> newOccupied{};
    const int oldActive = store.activeSlot;
    int newActive = 0;
    bool activeFound = false;
    int n = 0;
    for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        if (!store.occupied[idx]) continue;
        newSlots[static_cast<std::size_t>(n)] = store.slots[idx];
        newOccupied[static_cast<std::size_t>(n)] = true;
        if (i == oldActive) {
            newActive = n;
            activeFound = true;
        }
        ++n;
    }
    store.slots = std::move(newSlots);
    store.occupied = newOccupied;
    store.activeSlot = activeFound ? newActive : 0;
    if (n > 0) store.activeSlot = std::clamp(store.activeSlot, 0, n - 1);
    return n;
}

} // namespace

int loadoutSlotCount(const BuildStore& store) {
    int n = 0;
    for (bool b : store.occupied) {
        if (b) ++n;
    }
    return n;
}

void normalizeLoadoutSlots(BuildStore& store, const Loadout& fallback) {
    const int n = compactLoadoutSlots(store);
    if (n == 0) {
        store.slots[0] = fallback;
        store.occupied[0] = true;
        store.activeSlot = 0;
    }
}

int addLoadoutSlot(BuildStore& store, const Loadout& templateLoadout) {
    normalizeLoadoutSlots(store, store.current);
    const int n = loadoutSlotCount(store);
    if (n >= LOADOUT_PRESET_SLOTS) return -1;
    const std::size_t idx = static_cast<std::size_t>(n);
    store.slots[idx] = templateLoadout;
    store.occupied[idx] = true;
    store.activeSlot = n;
    store.current = templateLoadout;
    return n;
}

bool deleteLoadoutSlot(BuildStore& store, int index) {
    const int n = compactLoadoutSlots(store);
    if (n <= 1 || index < 0 || index >= n) return false;
    for (int i = index; i + 1 < n; ++i) {
        store.slots[static_cast<std::size_t>(i)] = store.slots[static_cast<std::size_t>(i + 1)];
        store.occupied[static_cast<std::size_t>(i)] = store.occupied[static_cast<std::size_t>(i + 1)];
    }
    store.slots[static_cast<std::size_t>(n - 1)] = Loadout{};
    store.occupied[static_cast<std::size_t>(n - 1)] = false;
    if (store.activeSlot == index) {
        store.activeSlot = std::min(index, n - 2);
    } else if (store.activeSlot > index) {
        --store.activeSlot;
    }
    store.activeSlot = std::clamp(store.activeSlot, 0, n - 2);
    store.current = store.slots[static_cast<std::size_t>(store.activeSlot)];
    return true;
}

std::string toText(const Appearance& appearance) {
    std::string out;
    auto append = [&out](const char* name, const std::string& id) {
        if (id.empty()) return;
        if (!out.empty()) out += ',';
        out += name;
        out += '=';
        out += id;
    };
    append("skin", appearance.skin);
    append("head", appearance.head);
    append("face", appearance.face);
    append("back", appearance.back);
    append("picture", appearance.picture);
    append("banner", appearance.banner);
    return out.empty() ? std::string("-") : out;
}

Appearance appearanceFromText(const std::string& text) {
    Appearance appearance;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find(',', start);
        if (end == std::string::npos) end = text.size();
        const std::string entry = text.substr(start, end - start);
        start = end + 1;
        const std::size_t eq = entry.find('=');
        if (eq == std::string::npos) continue;
        const std::string name = entry.substr(0, eq);
        const std::string id = entry.substr(eq + 1);
        bool ok = !id.empty() && id.size() <= 40;
        for (const char c : id) ok = ok && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_');
        if (!ok) continue;
        if (name == "skin") appearance.skin = id;
        else if (name == "head") appearance.head = id;
        else if (name == "face") appearance.face = id;
        else if (name == "back") appearance.back = id;
        else if (name == "picture") appearance.picture = id;
        else if (name == "banner") appearance.banner = id;
    }
    return appearance;
}

std::string toText(const BuildStore& store) {
    std::string out;
    out += "# Milly loadouts. Written by the workbench (key B in-game).\n";
    out += "# primary = primary weapon, tactical = tactical grenade, followed by each weapon build.\n";
    out += "current = \"" + toText(store.current) + "\"\n";
    if (!store.appearance.empty()) out += "appearance = \"" + toText(store.appearance) + "\"\n";
    if (store.activeSlot >= 0 && store.activeSlot < LOADOUT_PRESET_SLOTS &&
        store.occupied[static_cast<std::size_t>(store.activeSlot)]) {
        out += "active = " + std::to_string(store.activeSlot + 1) + "\n";
    }
    for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
        if (!store.occupied[static_cast<std::size_t>(i)]) continue;
        out += "slot_" + std::to_string(i + 1) + " = \"" + toText(store.slots[static_cast<std::size_t>(i)]) + "\"\n";
    }
    return out;
}

BuildStore buildStoreFromText(const std::string& text, const Values& values) {
    BuildStore store;
    bool hasActive = false;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const std::size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string name = line.substr(0, eq), val = line.substr(eq + 1);
        auto trimQuotes = [](std::string& s) {
            const std::size_t a = s.find_first_not_of(" \t\r\""), b = s.find_last_not_of(" \t\r\"");
            s = a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        };
        trimQuotes(name);
        trimQuotes(val);
        if (val.empty()) continue;

        if (name == "active") {
            const int num = std::atoi(val.c_str());
            if (num >= 1 && num <= LOADOUT_PRESET_SLOTS) {
                store.activeSlot = num - 1;
                hasActive = true;
            }
            continue;
        }
        if (name == "appearance") {
            store.appearance = appearanceFromText(val);
            continue;
        }

        Loadout build = loadoutFromText(val);
        sanitize(build, values);
        if (name == "current") {
            store.current = build;
        } else if (name.rfind("slot_", 0) == 0) {
            const int num = std::atoi(name.c_str() + 5);
            if (num >= 1 && num <= LOADOUT_PRESET_SLOTS) {
                store.slots[static_cast<std::size_t>(num - 1)] = build;
                store.occupied[static_cast<std::size_t>(num - 1)] = true;
            }
        }
    }
    if (!hasActive || store.activeSlot < 0 || store.activeSlot >= LOADOUT_PRESET_SLOTS ||
        !store.occupied[static_cast<std::size_t>(store.activeSlot)]) {
        int match = -1;
        for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
            if (store.occupied[static_cast<std::size_t>(i)] && store.slots[static_cast<std::size_t>(i)] == store.current) {
                match = i;
                break;
            }
        }
        if (match < 0) {
            for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
                if (store.occupied[static_cast<std::size_t>(i)]) {
                    match = i;
                    break;
                }
            }
        }
        store.activeSlot = match >= 0 ? match : 0;
    }
    return store;
}

BuildStore loadBuildStore(const std::string& file, const Values& values) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return BuildStore{};
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return buildStoreFromText(content, values);
}

bool saveBuildStore(const BuildStore& store, const std::string& file) {
    std::ofstream out(file, std::ios::binary);
    if (!out) return false;
    const std::string content = toText(store);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(out);
}

} // namespace milly
