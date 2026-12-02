// The Renderer: draws primitive shapes (Box, Cylinder, Wedge, Bevel, Cone, Frustum)
// with sunlight, near and far shadows, brief light flashes, SSAO,
// bloom, tone mapping, and anti-aliasing.
// All parts of the same shape are submitted in ONE instanced draw call.
#pragma once

#include "client/gl_extra.h"
#include "client/renderer_types.h"

#include <raylib.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace milly {

struct RendererSettings {
    int width = 1280;
    int height = 720;
    int msaa = 4;                  // MSAA samples (1 = off, 2, 4)
    int shadowResolution = 2048;   // near shadow map (1024, 2048, 4096)
    bool distantShadows = true;    // second shadow cascade for distance
    bool postEffects = true;       // bloom and brief light flashes
    bool ssao = true;              // screen-space ambient occlusion
    int renderScalePercent = 100;  // 3D resolution in percent (50..100, HUD stays crisp)
    float brightness = 1.0f;       // image brightness (0.5..1.5)
    std::string shaderDir = "assets/shader";
};

// Request for a real GPU-rendered skin preview tile (scene.fs + tone mapping).
struct SkinPreviewRequest {
    std::string id;                              // "" = default (unpainted weapon steel), otherwise attachment ID
    unsigned int color = 0x2B2F36u;              // base color 0xRRGGBB
    InstanceKind kind = InstanceKind::WeaponSteel; // shader material / camo pattern
    bool animated = false;                       // true for animated/reactive skins (live with skinTime/Heat/Tier)
    // Player profile: wide banner (512x128, flat from front) instead of catalog tile.
    // The id carries the prefix "banner:" (see profileBannerKey) so tile and banner can coexist.
    bool banner = false;
};

// Request for a real GPU-rendered 3D accessory preview thumbnail (actual 3D geometry + scene.fs + ACES tone mapping).
struct AccessoryPreviewRequest {
    std::string key;                 // key in skinPreviewTextures() (e.g. "acc:face_shades")
    unsigned int color = 0xFFFFFFu;  // item color (invalidates cache if changed)
    std::vector<Instance> instances; // actual 3D parts in local meters
    Vec3 center{};                   // model bounding center
    float yawDeg = 26.0f;            // camera orbit yaw (0 = +Z front, 180 = -Z back)
    float pitchDeg = 14.0f;          // camera elevation pitch in degrees
};

class Renderer {
public:
    bool start(const RendererSettings& settings, std::string* error);
    // Applies changed graphics settings at runtime (rebuilds only necessary buffers).
    bool update(const RendererSettings& settings, std::string* error);
    void shutdown();

    // Renders real GPU preview textures (256x144 sRGB) directly with scene.fs + tone mapping.
    // Static skins are cached; animated/reactive skins update live while requested.
    void updateSkinPreviews(const std::vector<SkinPreviewRequest>& requests, float skinTime,
                            float skinHeat, float skinTier);
    // Real 3D GPU preview thumbnails for profile accessories (256x192 sRGB, 4x MSAA + depth, cached once).
    bool needsAccessoryPreviews(std::uint64_t valuesChecksum) const;
    void updateAccessoryPreviews(const std::vector<AccessoryPreviewRequest>& requests, std::uint64_t valuesChecksum);
    const std::unordered_map<std::string, unsigned int>& skinPreviewTextures() const { return skinPreviewIds_; }

    // Draws the 3D scene including shadows, SSAO, soft particles, weapon, and post-processing.
    // Afterward raylib 2D commands (HUD) can be drawn at full resolution until endFrame().
    void beginFrame(const CameraData& camera, const std::vector<Instance>& instances, Vec3 shadowCenter,
                    float shadowRadius, const std::vector<Instance>* nearView = nullptr, float nearFovDeg = 50.0f,
                    const FrameEffects* effects = nullptr, const std::vector<SoftParticle>* soft = nullptr,
                    const Mood* mood = nullptr);
    void endFrame();

    // Presents the finished frame to the window.
    void present();

    // Reads back the finished frame (for screenshots). Caller frees with UnloadImage.
    Image readFrame() const;

    int width() const { return settings_.width; }
    int height() const { return settings_.height; }
    int width3d() const { return width3d_; }
    int height3d() const { return height3d_; }
    int msaa() const { return msaa_.samples; }
    int shadowResolution() const { return settings_.shadowResolution; }
    bool distantShadows() const { return settings_.distantShadows; }
    bool postEffects() const { return settings_.postEffects; }
    bool ssao() const { return settings_.ssao; }
    int renderScalePercent() const { return settings_.renderScalePercent; }
    int lastInstances() const { return lastInstances_; }
    int lastSoft() const { return lastSoft_; }
    int lastLights() const { return lastLights_; }
    bool softOk() const { return softOk_; }

private:
    struct GpuInstance {
        float transform[16];
        float color[4];
    };

    bool createFrameBuffers(std::string* error);
    void destroyFrameBuffers();
    bool createShadowBuffers(std::string* error);
    void destroyShadowBuffers();

    void uploadInstances(const std::vector<Instance>& instances, int shadowlessCount);
    void drawInstances(bool depthOnly);
    void drawSoft(const std::vector<SoftParticle>& soft, const CameraData& camera, const Matrix& viewProj,
                  bool thermal);
    void drawCones(const FrameEffects& effects, const CameraData& camera, const Matrix& viewProj);
    void computeAndApplySsao(const CameraData& camera, const Matrix& viewProj);
    void computeBloom();
    void runPostProcessing(bool thermal);
    void uploadPointLights(const FrameEffects* effects, bool allowed);
    void uploadEnemyLights(const FrameEffects* effects, bool allowed);
    void drawSky(const Matrix& viewProj, const Mood& m);

    RendererSettings settings_;
    int width3d_ = 1280;
    int height3d_ = 720;

    MsaaTarget msaa_;
    ColorTarget hdrFrame_;
    RenderTexture2D finalTarget_{}; // final sRGB image at full resolution (source for window and screenshot)

    // Two shadow cascades: [0] Near (sharp), [1] Far (entire map).
    unsigned int shadowFbo_[2] = {0, 0};
    unsigned int shadowDepth_[2] = {0, 0};
    int shadowSize_[2] = {0, 0};

    // SSAO at half 3D resolution and bloom pyramid (4 levels).
    static constexpr int BLOOM_LEVELS = 4;
    ColorTarget ssaoRaw_;
    ColorTarget ssaoBlur_;
    ColorTarget bloom_[BLOOM_LEVELS];
    unsigned int fullscreenVao_ = 0;

    Shader scene_{};
    Shader depth_{};
    Shader ssao_{};
    Shader ssaoBlurShader_{};
    Shader ssaoApply_{};
    Shader bloomDown_{};
    Shader bloomUp_{};
    Shader post_{};
    Shader sky_{};

    Mesh shapes_[SHAPE_COUNT]{};
    unsigned int instanceBuffers_[SHAPE_COUNT] = {};
    int instanceCapacities_[SHAPE_COUNT] = {};
    std::vector<GpuInstance> groups_[SHAPE_COUNT];
    int shadowCounts_[SHAPE_COUNT] = {};
    int totalCounts_[SHAPE_COUNT] = {};
    int lastInstances_ = 0;
    int lastLights_ = 0;

    int locViewProj_ = -1, locLightDir_ = -1, locLightColor_ = -1, locSky_ = -1, locGround_ = -1;
    int locEye_ = -1, locFogColor_ = -1, locFogDensity_ = -1;
    int locLightVP_ = -1, locShadowMap_ = -1, locShadowTexel_ = -1, locShadowWorldTexel_ = -1;
    int locLightVPFar_ = -1, locShadowMapFar_ = -1, locShadowTexelFar_ = -1, locShadowWorldTexelFar_ = -1;
    int locDistantShadowsOn_ = -1;
    int locDepthLightVP_ = -1;
    int locThermal_ = -1, locFlashlightPos_ = -1, locFlashlightDir_ = -1, locFlashlightStrength_ = -1;
    int locLightCount_ = -1, locLightPosRadius_ = -1, locLightColorPoint_ = -1;
    int locEnemyLightCount_ = -1, locEnemyLightPosRange_ = -1, locEnemyLightDirStrength_ = -1, locEnemyLightColor_ = -1;
    int locWeaponInv_ = -1, locWeaponPatternOn_ = -1;
    int locSkinTime_ = -1, locSkinHeat_ = -1, locSkinTier_ = -1, locSkinAim_ = -1;

    // Uniforms for SSAO, Bloom, and Post-processing.
    int locSsaoDepth_ = -1, locSsaoVP_ = -1, locSsaoInvVP_ = -1, locSsaoEye_ = -1, locSsaoTexel_ = -1;
    int locSsaoBlurMap_ = -1, locSsaoBlurDepth_ = -1, locSsaoBlurTexel_ = -1;
    int locSsaoApplyMap_ = -1;
    int locBloomDownSrc_ = -1, locBloomDownTexel_ = -1, locBloomDownFirst_ = -1;
    int locBloomUpSrc_ = -1, locBloomUpTexel_ = -1;
    int locPostHdr_ = -1, locPostBloom_ = -1, locPostBloomStrength_ = -1, locPostToneMapping_ = -1, locPostBrightness_ = -1;
    int locSkyInvVP_ = -1, locSkyLight_ = -1, locSkyHorizon_ = -1, locSkyZenith_ = -1;
    int locSkySun_ = -1, locSkyCloud_ = -1, locSkyCloudShadow_ = -1, locSkyCover_ = -1, locSkySunStrength_ = -1;

    // Soft particles.
    Shader soft_{};
    Mesh softCube_{};
    unsigned int softBuffer_ = 0;
    int softCapacity_ = 0;
    int lastSoft_ = 0;
    bool softOk_ = true;
    DepthCopy depthCopy_;
    std::vector<SoftParticle> softSorted_;
    std::vector<std::pair<float, int>> softOrder_;
    int locSViewProj_ = -1, locSInv_ = -1, locSEye_ = -1, locSDepth_ = -1, locSScreen_ = -1;
    int locSLight_ = -1, locSLightColor_ = -1, locSSky_ = -1, locSGround_ = -1, locSFog_ = -1, locSFogDensity_ = -1;
    int locSThermal_ = -1;

    // Volumetric flashlight cones during blackout (1 instanced draw call).
    Shader cone_{};
    Mesh coneMesh_{};
    unsigned int coneBuffer_ = 0;
    int coneCapacity_ = 0;
    int locCViewProj_ = -1, locCInv_ = -1, locCEye_ = -1, locCDepth_ = -1, locCScreen_ = -1;

    // Real GPU-rendered skin preview textures for the workbench catalog.
    struct SkinPreviewTarget {
        ColorTarget srgb;
        unsigned int color = 0;
        InstanceKind kind = InstanceKind::WeaponSteel;
        float brightness = -1.0f;
    };
    ColorTarget skinPreviewHdr_;
    ColorTarget skinBannerHdr_; // HDR intermediate target for profile banners (512x128)
    MsaaTarget accessoryPreviewMsaa_; // MSAA + depth HDR target for 3D accessory thumbnails (256x192)
    ColorTarget accessoryPreviewHdr_; // Resolved HDR intermediate target for 3D accessory thumbnails
    std::uint64_t accessoryPreviewChecksum_ = 0;
    float accessoryPreviewBrightness_ = -1.0f;
    std::unordered_map<std::string, SkinPreviewTarget> skinPreviews_;
    std::unordered_map<std::string, unsigned int> skinPreviewIds_;
};

} // namespace milly
