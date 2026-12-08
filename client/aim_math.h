// Unified ADS/scope sensitivity math (Monitor Distance Vertical / Uniform Soldier Aiming).
// Matches camera projection in client/scene_frame.cpp where zoomed vertical half-tangent scales
// directly by `zoomRatio` = tan(zoomedVertFov / 2) / tan(hipVertFov / 2).
#pragma once

#include <algorithm>
#include <cmath>

namespace milly {

// Default vertical monitor distance coefficient (133% ~= 4/3: CS2 / Battlefield / CoD standard;
// matches 75% horizontal screen distance on 16:9).
inline constexpr float DEFAULT_ADS_MONITOR_COEFF = 1.33f;
inline constexpr float MIN_ADS_MONITOR_COEFF = 0.0f;
inline constexpr float MAX_ADS_MONITOR_COEFF = 2.0f;

// Smoothstep ease (3t^2 - 2t^3), matching scene_frame.cpp's camera zoom transition.
inline float adsZoomEase(float aimRatio) {
    const float t = std::clamp(aimRatio, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Optical zoom ratio at a given ADS progress (0 = hipfire -> 1.0, 1 = full ADS -> targetAdsFov),
// matching scene_frame.cpp: pow(clamp(targetAdsFov, 0.05, 1.0), smoothstep(aimRatio)).
inline float adsOpticalZoomRatio(float targetAdsFov, float aimRatio) {
    const float ease = adsZoomEase(aimRatio);
    return std::pow(std::clamp(targetAdsFov, 0.05f, 1.0f), ease);
}

// Computes the sensitivity multiplier for a given optical zoom ratio using Monitor Distance Vertical (MDV).
//   hipHorizontalFovDeg : player's horizontal FOV in degrees (e.g. 90..140)
//   aspectRatio         : viewport width / height (e.g. 16/9)
//   zoomRatio           : current optical zoom factor in (0, 1], matching scene_frame.cpp
//                         (1.0 = hipfire, 0.125 = 8x scope, 0.78 = iron sights)
//   coeff               : vertical monitor distance coefficient (0.00 = crosshair center,
//                         1.33 = CS2 / BF / CoD 75% on 16:9, 1.78 = Valorant 100% on 16:9)
inline float monitorDistanceSensitivityScale(float hipHorizontalFovDeg, float aspectRatio,
                                             float zoomRatio, float coeff) {
    const float z = std::clamp(zoomRatio, 0.01f, 1.0f);
    if (z >= 0.99999f) return 1.0f;
    const float c = std::clamp(coeff, MIN_ADS_MONITOR_COEFF, MAX_ADS_MONITOR_COEFF);
    if (c <= 1e-4f) {
        // 0% Monitor Distance (focal-length / crosshair-center match):
        // since tan(curVertFov / 2) = tan(hipVertFov / 2) * z, the exact tangent ratio is z.
        return z;
    }
    constexpr float DEG_TO_RAD = 3.14159265358979323846f / 180.0f;
    const float clampedFov = std::clamp(hipHorizontalFovDeg, 10.0f, 170.0f);
    const float aspect = std::max(aspectRatio, 0.1f);
    const float hipHalfTan = std::tan(clampedFov * 0.5f * DEG_TO_RAD) / aspect;
    const float denom = std::atan(c * hipHalfTan);
    if (denom <= 1e-6f) return z;
    return std::atan(c * hipHalfTan * z) / denom;
}

} // namespace milly
