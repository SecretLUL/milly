// Automated 3D geometry checker for weapon models (Weapon Build Pipeline, Step 1).
// Checks mathematically without graphics/window:
//   1. Connectivity of all parts (0 floating islands; explicit exceptions via PART_ALLOW_FLOAT)
//   2. Z-fighting (coplanar overlapping outer faces, split into critical vs. same-material)
//   3. Skin coverage & missed accent parts (e.g. Streak Energy / Dark Matter)
//   4. All compatible attachments and animated poses (bolt, reload, pump, bipod, ADS)
#pragma once

#include "client/weapon_model.h"
#include "core/values.h"

#include <string>
#include <vector>

namespace milly {

struct GeometryCheckOptions {
    float contactTolerance = 0.0015f; // meters: up to 1.5 mm OBB gap counts as connected
    float zFightPlaneDist = 0.00012f; // meters: coplanar outer faces under 0.12 mm (real depth-buffer flicker)
    float zFightMinArea = 4.0e-6f;    // m^2: at least 4 mm^2 overlap
    float zFightMinEdge = 0.0012f;    // meters: at least 1.2 mm in both directions
};

struct FloatingIsland {
    int partCount = 0;
    int firstPart = -1;
    Vec3 center{};
    Vec3 size{};
    float minGapMm = 0.0f;
    unsigned int color = 0;
    InstanceKind kind = InstanceKind::Normal;
};

struct ZFightIssue {
    int partA = -1;
    int partB = -1;
    Vec3 pos{};
    Vec3 normal{};
    float planeDistMm = 0.0f;
    float areaMm2 = 0.0f;
    unsigned int colorA = 0;
    unsigned int colorB = 0;
    InstanceKind kindA = InstanceKind::Normal;
    InstanceKind kindB = InstanceKind::Normal;
    bool critical = false; // different color or different material -> visible flicker
};

struct SkinCheckReport {
    std::string skinId;
    float coveragePercent = 0.0f;
    int camoedParts = 0;
    int totalParts = 0;
    std::vector<int> missedAccentParts; // color changed by skin, but InstanceKind != skin!
};

struct GeometryReport {
    int totalParts = 0;
    int checkedParts = 0;
    int markedFloatingParts = 0;
    int invalidMatrices = 0;
    Vec3 aabbMin{};
    Vec3 aabbMax{};
    std::vector<FloatingIsland> islands;
    std::vector<ZFightIssue> criticalZFights;
    std::vector<ZFightIssue> sameMaterialZFights;

    bool isClean() const {
        return checkedParts > 0 && invalidMatrices == 0 && islands.empty() && criticalZFights.empty();
    }
};

struct CaseCheckReport {
    std::string description;
    GeometryReport geometry;
};

struct WeaponFullReport {
    WeaponClass weaponClass = WeaponClass::AssaultRifle;
    std::string id;
    GeometryReport base;
    std::vector<CaseCheckReport> attachmentErrors;
    std::vector<CaseCheckReport> poseErrors;
    std::vector<SkinCheckReport> skins;
    int checkedAttachments = 0;
    int checkedPoses = 0;
    int totalCriticalZFights = 0;
    int totalSameMaterialZFights = 0;

    bool isClean() const;
};

// Checks a single built WeaponModel (connectivity, matrices, Z-fighting).
GeometryReport checkWeaponModel(const WeaponModel& model, const GeometryCheckOptions& opt = {});

// Checks skin coverage & missed accent parts for a single cosmetic attachment.
SkinCheckReport checkWeaponSkin(const Values& values, WeaponClass weaponClass, const AttachmentValues& skin);

// Full check of a weapon: base + all compatible attachments + full loadout + animated poses + skins.
WeaponFullReport checkWeaponFull(const Values& values, WeaponClass weaponClass, const GeometryCheckOptions& opt = {});

// Special weapon check (e.g. "minigun"): base + several barrel rotations, no attachments/skins.
WeaponFullReport checkSpecialWeaponFull(SpecialWeaponModel weapon, const GeometryCheckOptions& opt = {});

// Formats a compact, human-readable report for a weapon.
std::string formatWeaponCheckReport(const WeaponFullReport& report);

} // namespace milly
