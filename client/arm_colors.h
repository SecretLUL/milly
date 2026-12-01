// First-person arm colors (player profile): sleeve, cuff, glove, and knuckle guard follow the selected
// character skin. This is the single source of truth for these four colors.
//
// Everything else remains untouched:
// - Weapon models (client/weapons/*.cpp) build their hands in the fixed default colors
//   (ARM_DEFAULT, aliased in builder.h as GLOVE/KNUCKLE/SLEEVE/CUFF). These four values act as sentinel
//   markers: WeaponBuilder::tone() keeps camo patterns off them, and the weapon checker / weapon skins
//   never see anything else.
// - When drawing the first-person view, armColor(...) swaps the markers for the active skin's colors.
//   With the default skin this is an identity swap: the image stays bit-for-bit identical.
//
// Deliberately free of raylib and values: the weapon model library is also built for milly_tests.
#pragma once

namespace milly {

struct ArmColors {
    unsigned int sleeve = 0x39422F;   // Default skin "SpecOps": original arm colors
    unsigned int cuff = 0x22261E;
    unsigned int glove = 0x26262A;
    unsigned int knuckle = 0x3A3D44;

    bool operator==(const ArmColors&) const = default;
};

inline constexpr ArmColors ARM_DEFAULT{};

namespace arm_internal {
inline ArmColors active{}; // applies to the frame currently being built (set per frame)
}

// Arm colors of the player whose first-person view is currently being drawn.
inline const ArmColors& armColors() {
    return arm_internal::active;
}
inline void setArmColors(const ArmColors& colors) {
    arm_internal::active = colors;
}

// Weapon model part color -> rendered color: the four arm markers become the skin, everything else stays.
inline unsigned int armColor(unsigned int modelColor) {
    const ArmColors& c = arm_internal::active;
    if (modelColor == ARM_DEFAULT.sleeve) return c.sleeve;
    if (modelColor == ARM_DEFAULT.cuff) return c.cuff;
    if (modelColor == ARM_DEFAULT.glove) return c.glove;
    if (modelColor == ARM_DEFAULT.knuckle) return c.knuckle;
    return modelColor;
}

} // namespace milly
