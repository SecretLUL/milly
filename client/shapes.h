// Primitive shapes and material/skin kinds for 3D instances.
// Deliberately free of raylib/OpenGL/Windows so the weapon model and
// automated 3D geometry checker also run in pure core/Linux builds.
#pragma once

#include <cstdint>

namespace milly {

// Primitive shapes: all in unit space [-0.5 .. +0.5]^3, drawn instanced.
enum class Shape : std::uint8_t {
    Box = 0,      // Unit cube
    Cylinder = 1, // Cylinder along Y (diameter 1, height 1, 16 sides)
    Wedge = 2,    // Triangular prism (bottom y=-0.5, back z=+0.5, sloped to front)
    Bevel = 3,    // Box with beveled edges (low-poly with edge highlights)
    Cone = 4,     // Closed cone along Y (base y=-0.5 d=1, tip y=+0.5, 16 sides)
    Frustum = 5,  // Closed frustum along Y (base y=-0.5 d=1, top y=+0.5 d=0.5, 16 sides)
};
inline constexpr int SHAPE_COUNT = 6;

// How an instance part is shaded/drawn.
enum class InstanceKind {
    Emissive = 0, // unlit, no shadows (muzzle flash, tracer, laser)
    Normal = 1,
    Grid = 2,     // map: with 1 m measurement grid
    Warm = 3,     // figures: lit normally, glow bright in thermal view
    // Weapon camo patterns, drawn in shader:
    Woodland = 4,
    Tiger = 5,
    Digital = 6,
    Gold = 7,
    Diamond = 8,
    Glass = 9,    // glossy lenses and optics
    // Industrial world surfaces (10..10.9 reserved for faded-out bodies):
    Asphalt = 12,
    Concrete = 13,
    Corrugated = 14,
    Grate = 15,
    Wood = 16,
    Rust = 17,
    // Weapon surfaces:
    WeaponSteel = 18,   // brushed dark weapon steel with crisp edge highlights
    WeaponPolymer = 19, // matte, finely textured tactical polymer / grip
    WeaponBare = 20,    // bare machined steel (bolt, chamber, screws)
    // Extended weapon skins (Tactical 21..26, Design 27..32, Metal & Crystal 33..39, Animated 40..49, Reactive 50..51):
    Arctic = 21,
    Carbon = 22,
    Splinter = 23,
    Hex = 24,
    BloodTiger = 25,
    Hazard = 26,
    Topography = 27,
    Prototype = 28,
    Viper = 29,
    Marble = 30,
    Wasteland = 31,
    Splatter = 32,
    Chrome = 33,
    Copper = 34,
    Damascus = 35,
    Titanium = 36,
    Obsidian = 37,
    Ruby = 38,
    Emerald = 39,
    Magma = 40,
    Plasma = 41,
    Circuit = 42,
    Lightning = 43,
    DataStream = 44,
    Galaxy = 45,
    Mercury = 46,
    Biohazard = 47,
    Hologram = 48,
    DarkMatter = 49,
    Overheated = 50,
    StreakEnergy = 51,
    Leopard = 52,
    LeopardPink = 53,
    // Additional weapon skins (Tactical/Design 54..57, Special/Metallic/Animated/Reactive 58..65):
    MulticamArid = 54,
    NightOps = 55,
    Sakura = 56,
    CrimsonCarbon = 57,
    Synthwave = 58,
    Sapphire = 59,
    Platinum = 60,
    Cobalt = 61,
    Aurora = 62,
    VoidRift = 63,
    Frostbite = 64,
    Bloodlust = 65,
};

} // namespace milly
