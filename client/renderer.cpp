#include "client/renderer.h"
#include "client/renderer_meshes.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace milly {

namespace {

// Instance attribute locations in the shader (see assets/shader/scene.vs).
constexpr unsigned int LOC_TRANSFORM = 10; // occupies 10..13
constexpr unsigned int LOC_COLOR = 14;
constexpr unsigned int LOC_EXTRA = 15;     // soft particles only (assets/shader/soft.vs)
constexpr unsigned int LOC_EXTRA2 = 9;     // soft particles only
constexpr int SHADOW_TEX_SLOT = 10;
constexpr int DEPTH_TEX_SLOT = 11;
constexpr int SHADOW_FAR_SLOT = 12;
constexpr int POST_TEX_A = 13;
constexpr int POST_TEX_B = 14;

// Sun: angled forward and to the side so shadows fall visibly toward the camera
// (the initial scenes look toward +Z).
const Vector3 LIGHT_DIRECTION = Vector3Normalize(Vector3{0.55f, -0.80f, -0.40f});
constexpr float LIGHT_COLOR[3] = {1.00f, 0.96f, 0.88f};
constexpr float SKY_COLOR[3] = {0.34f, 0.40f, 0.48f};
constexpr float GROUND_COLOR[3] = {0.16f, 0.15f, 0.13f};
constexpr float FOG_COLOR[3] = {0.52f, 0.66f, 0.82f}; // linear; gives the sky tone
constexpr float FOG_DENSITY = 0.006f;

Vector3 toRaylib(Vec3 v) {
    return Vector3{v.x, v.y, v.z};
}

// Computes the sun's view-projection matrix, snapped to shadow texels to prevent shimmering.
Matrix computeLightVP(Vec3 centerWorld, float radius, int resolution, Vec3 lightDir) {
    const Vector3 forward = Vector3Normalize(toRaylib(lightDir));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, Vector3{0.0f, 1.0f, 0.0f}));
    const Vector3 up = Vector3CrossProduct(right, forward);
    const float worldTexel = 2.0f * radius / static_cast<float>(std::max(resolution, 1));
    Vector3 center = toRaylib(centerWorld);
    const float cr = std::floor(Vector3DotProduct(center, right) / worldTexel) * worldTexel;
    const float cu = std::floor(Vector3DotProduct(center, up) / worldTexel) * worldTexel;
    const float cf = Vector3DotProduct(center, forward);
    center = Vector3Add(Vector3Add(Vector3Scale(right, cr), Vector3Scale(up, cu)), Vector3Scale(forward, cf));

    const float dist = std::max(radius * 2.0f, 60.0f);
    const Vector3 lightEye = Vector3Subtract(center, Vector3Scale(forward, dist));
    const Matrix lightView = MatrixLookAt(lightEye, center, up);
    const Matrix lightProj = MatrixOrtho(-radius, radius, -radius, radius, 0.5, dist * 2.5);
    return MatrixMultiply(lightView, lightProj);
}

// The three camera axes in world space.
struct CameraAxes {
    Vec3 right, up, forward;
};
CameraAxes cameraAxes(const CameraData& camera) {
    CameraAxes a;
    a.forward = lookDirection(camera.yaw, camera.pitch);
    const Vec3 flatRight{-std::cos(camera.yaw), 0.0f, std::sin(camera.yaw)};
    const Vec3 levelUp = cross(flatRight, a.forward);
    const float c = std::cos(camera.roll), s = std::sin(camera.roll);
    a.right = flatRight * c + levelUp * s;
    a.up = levelUp * c - flatRight * s;
    return a;
}

} // namespace

Mood moodDefault() {
    Mood s;
    s.lightDir = normalized({0.55f, -0.80f, -0.40f});
    return s;
}

Mood moodAfternoon() {
    Mood s;
    s.lightDir = normalized({0.78f, -0.42f, -0.46f});
    s.lightColor[0] = 1.25f;
    s.lightColor[1] = 0.94f;
    s.lightColor[2] = 0.64f;
    s.skyColor[0] = 0.25f;
    s.skyColor[1] = 0.34f;
    s.skyColor[2] = 0.48f;
    s.groundColor[0] = 0.16f;
    s.groundColor[1] = 0.13f;
    s.groundColor[2] = 0.10f;
    s.fogColor[0] = 0.68f;
    s.fogColor[1] = 0.60f;
    s.fogColor[2] = 0.54f;
    s.fogDensity = 0.0052f;
    s.skyShader = true;
    s.zenithColor[0] = 0.09f;
    s.zenithColor[1] = 0.23f;
    s.zenithColor[2] = 0.54f;
    s.sunColor[0] = 1.55f;
    s.sunColor[1] = 0.92f;
    s.sunColor[2] = 0.42f;
    s.cloudColor[0] = 1.12f;
    s.cloudColor[1] = 0.90f;
    s.cloudColor[2] = 0.72f;
    s.cloudShadow[0] = 0.26f;
    s.cloudShadow[1] = 0.30f;
    s.cloudShadow[2] = 0.42f;
    s.cloudCover = 0.54f;
    s.sunStrength = 1.0f;
    return s;
}

Mood moodOvercast() {
    Mood s;
    s.lightDir = normalized({0.45f, -0.82f, -0.35f});
    s.lightColor[0] = 0.72f;
    s.lightColor[1] = 0.78f;
    s.lightColor[2] = 0.86f;
    s.skyColor[0] = 0.42f;
    s.skyColor[1] = 0.48f;
    s.skyColor[2] = 0.56f;
    s.groundColor[0] = 0.17f;
    s.groundColor[1] = 0.18f;
    s.groundColor[2] = 0.19f;
    s.fogColor[0] = 0.48f;
    s.fogColor[1] = 0.55f;
    s.fogColor[2] = 0.63f;
    s.fogDensity = 0.0078f;
    s.skyShader = true;
    s.zenithColor[0] = 0.26f;
    s.zenithColor[1] = 0.33f;
    s.zenithColor[2] = 0.42f;
    s.sunColor[0] = 0.85f;
    s.sunColor[1] = 0.90f;
    s.sunColor[2] = 0.96f;
    s.cloudColor[0] = 0.68f;
    s.cloudColor[1] = 0.73f;
    s.cloudColor[2] = 0.78f;
    s.cloudShadow[0] = 0.34f;
    s.cloudShadow[1] = 0.38f;
    s.cloudShadow[2] = 0.45f;
    s.cloudCover = 0.78f;
    s.sunStrength = 0.18f;
    return s;
}

Mood moodDusk() {
    Mood s;
    s.lightDir = normalized({0.84f, -0.22f, -0.49f});
    s.lightColor[0] = 0.78f;
    s.lightColor[1] = 0.42f;
    s.lightColor[2] = 0.20f;
    s.skyColor[0] = 0.10f;
    s.skyColor[1] = 0.15f;
    s.skyColor[2] = 0.27f;
    s.groundColor[0] = 0.06f;
    s.groundColor[1] = 0.07f;
    s.groundColor[2] = 0.11f;
    s.fogColor[0] = 0.22f;
    s.fogColor[1] = 0.20f;
    s.fogColor[2] = 0.28f;
    s.fogDensity = 0.0075f;
    s.skyShader = true;
    s.zenithColor[0] = 0.025f;
    s.zenithColor[1] = 0.045f;
    s.zenithColor[2] = 0.14f;
    s.sunColor[0] = 1.65f;
    s.sunColor[1] = 0.56f;
    s.sunColor[2] = 0.16f;
    s.cloudColor[0] = 0.68f;
    s.cloudColor[1] = 0.32f;
    s.cloudColor[2] = 0.20f;
    s.cloudShadow[0] = 0.08f;
    s.cloudShadow[1] = 0.10f;
    s.cloudShadow[2] = 0.18f;
    s.cloudCover = 0.50f;
    s.sunStrength = 0.85f;
    return s;
}

Mood moodBlackout() {
    Mood s;
    s.lightDir = normalized({0.35f, -0.85f, -0.35f});
    s.lightColor[0] = 0.06f;
    s.lightColor[1] = 0.08f;
    s.lightColor[2] = 0.13f;
    s.skyColor[0] = 0.022f;
    s.skyColor[1] = 0.030f;
    s.skyColor[2] = 0.052f;
    s.groundColor[0] = 0.014f;
    s.groundColor[1] = 0.015f;
    s.groundColor[2] = 0.020f;
    s.fogColor[0] = 0.015f;
    s.fogColor[1] = 0.020f;
    s.fogColor[2] = 0.032f;
    s.fogDensity = 0.015f;
    s.skyShader = true;
    s.zenithColor[0] = 0.008f;
    s.zenithColor[1] = 0.014f;
    s.zenithColor[2] = 0.035f;
    s.sunColor[0] = 0.18f;
    s.sunColor[1] = 0.24f;
    s.sunColor[2] = 0.38f;
    s.cloudColor[0] = 0.05f;
    s.cloudColor[1] = 0.07f;
    s.cloudColor[2] = 0.11f;
    s.cloudShadow[0] = 0.015f;
    s.cloudShadow[1] = 0.020f;
    s.cloudShadow[2] = 0.035f;
    s.cloudCover = 0.62f;
    s.sunStrength = 0.0f;
    return s;
}

Mood lerpMood(Mood a, Mood b, float t) {
    const float u = std::clamp(t, 0.0f, 1.0f);
    if (u <= 0.0f) return a;
    if (u >= 1.0f) return b;
    Mood s;
    s.lightDir = normalized(lerp(a.lightDir, b.lightDir, u));
    auto mix3 = [&](const float x[3], const float y[3], float out[3]) {
        for (int i = 0; i < 3; ++i) out[i] = x[i] + (y[i] - x[i]) * u;
    };
    mix3(a.lightColor, b.lightColor, s.lightColor);
    mix3(a.skyColor, b.skyColor, s.skyColor);
    mix3(a.groundColor, b.groundColor, s.groundColor);
    mix3(a.fogColor, b.fogColor, s.fogColor);
    s.fogDensity = a.fogDensity + (b.fogDensity - a.fogDensity) * u;
    s.skyShader = a.skyShader || b.skyShader;
    mix3(a.zenithColor, b.zenithColor, s.zenithColor);
    mix3(a.sunColor, b.sunColor, s.sunColor);
    mix3(a.cloudColor, b.cloudColor, s.cloudColor);
    mix3(a.cloudShadow, b.cloudShadow, s.cloudShadow);
    s.cloudCover = a.cloudCover + (b.cloudCover - a.cloudCover) * u;
    s.sunStrength = a.sunStrength + (b.sunStrength - a.sunStrength) * u;
    return s;
}

Instance makeInstance(const Mat4& transform, unsigned int colorRgb, InstanceKind kind, Shape shape) {
    Instance inst;
    std::memcpy(inst.transform, transform.m, sizeof inst.transform);
    inst.color[0] = linearChannel((colorRgb >> 16) & 0xFFu);
    inst.color[1] = linearChannel((colorRgb >> 8) & 0xFFu);
    inst.color[2] = linearChannel(colorRgb & 0xFFu);
    inst.color[3] = static_cast<float>(static_cast<int>(kind));
    inst.shape = shape;
    return inst;
}

SoftParticle makeSoftParticle(const Mat4& transform, const float color[3], float density, float emissive,
                              float additive, float noise, float offset, float core) {
    SoftParticle w;
    std::memcpy(w.transform, transform.m, sizeof w.transform);
    w.color[0] = color[0];
    w.color[1] = color[1];
    w.color[2] = color[2];
    w.color[3] = std::max(density, 0.0f);
    w.extra[0] = std::clamp(emissive, 0.0f, 1.0f);
    w.extra[1] = std::clamp(additive, 0.0f, 1.0f);
    w.extra[2] = std::clamp(noise, 0.0f, 1.0f);
    w.extra[3] = offset;
    w.extra2[0] = std::clamp(core, 0.0f, 0.95f);
    w.extra2[1] = w.extra2[2] = w.extra2[3] = 0.0f;
    return w;
}

Instance makeFadedInstance(const Mat4& transform, unsigned int colorRgb, float fade, Shape shape) {
    Instance inst = makeInstance(transform, colorRgb, InstanceKind::Normal, shape);
    if (fade > 0.0f) inst.color[3] = 10.0f + 0.9f * std::min(fade, 1.0f);
    return inst;
}

LightCone makeLightCone(Vec3 pos, Vec3 dir, float len, float endRadius, const float color[3], float strength) {
    LightCone k;
    const Vec3 z = normalized(dir);
    const Vec3 helper = std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
    const Vec3 x = normalized(cross(helper, z));
    const Vec3 y = cross(z, x);
    const float r = std::max(endRadius, 0.05f);
    const float l = std::max(len, 0.1f);
    Mat4 m;
    m.m[0] = x.x * r, m.m[1] = x.y * r, m.m[2] = x.z * r;
    m.m[4] = y.x * r, m.m[5] = y.y * r, m.m[6] = y.z * r;
    m.m[8] = z.x * l, m.m[9] = z.y * l, m.m[10] = z.z * l;
    m.m[12] = pos.x, m.m[13] = pos.y, m.m[14] = pos.z;
    std::memcpy(k.transform, m.m, sizeof k.transform);
    k.color[0] = color[0];
    k.color[1] = color[1];
    k.color[2] = color[2];
    k.color[3] = std::max(strength, 0.0f);
    return k;
}

float verticalFov(float horizontalDeg, float aspectRatio) {
    const float clamped = std::clamp(horizontalDeg, 10.0f, 170.0f);
    const float half = std::tan(degToRad(clamped) * 0.5f) / std::max(aspectRatio, 0.1f);
    return 2.0f * std::atan(half) * 180.0f / PI;
}

Mat4 cameraTransform(const CameraData& camera) {
    const CameraAxes a = cameraAxes(camera);
    Mat4 m;
    m.m[0] = a.right.x, m.m[1] = a.right.y, m.m[2] = a.right.z;
    m.m[4] = a.up.x, m.m[5] = a.up.y, m.m[6] = a.up.z;
    m.m[8] = a.forward.x, m.m[9] = a.forward.y, m.m[10] = a.forward.z;
    m.m[12] = camera.eye.x, m.m[13] = camera.eye.y, m.m[14] = camera.eye.z;
    return m;
}

bool Renderer::createFrameBuffers(std::string* error) {
    auto fail = [&](const std::string& text) {
        if (error) *error = text;
        return false;
    };
    const int percent = std::clamp(settings_.renderScalePercent, 50, 100);
    width3d_ = std::max(64, (settings_.width * percent + 50) / 100);
    height3d_ = std::max(64, (settings_.height * percent + 50) / 100);

    msaa_ = createMsaaTarget(width3d_, height3d_, settings_.msaa, true);
    if (msaa_.fbo == 0) return fail("Failed to create MSAA HDR render target.");
    hdrFrame_ = createColorTarget(width3d_, height3d_, true, false);
    if (hdrFrame_.fbo == 0) return fail("Failed to create HDR intermediate target.");
    finalTarget_ = LoadRenderTexture(settings_.width, settings_.height);
    if (finalTarget_.id == 0) return fail("Failed to create final render target.");
    SetTextureFilter(finalTarget_.texture, TEXTURE_FILTER_BILINEAR);

    depthCopy_ = createDepthCopy(width3d_, height3d_);
    if (depthCopy_.fbo == 0) return fail("Failed to create depth copy for smoke and SSAO.");

    const int halfW = std::max(width3d_ / 2, 1);
    const int halfH = std::max(height3d_ / 2, 1);
    ssaoRaw_ = createColorTarget(halfW, halfH, false, true);
    ssaoBlur_ = createColorTarget(halfW, halfH, false, true);
    if (ssaoRaw_.fbo == 0 || ssaoBlur_.fbo == 0) {
        return fail("Failed to create SSAO buffers.");
    }

    int bw = halfW, bh = halfH;
    for (int i = 0; i < BLOOM_LEVELS; ++i) {
        bloom_[i] = createColorTarget(bw, bh, true, false);
        if (bloom_[i].fbo == 0) return fail("Failed to create bloom buffers.");
        bw = std::max(bw / 2, 1);
        bh = std::max(bh / 2, 1);
    }

    const float screenSize[2] = {static_cast<float>(width3d_), static_cast<float>(height3d_)};
    if (soft_.id && locSScreen_ >= 0) {
        SetShaderValue(soft_, locSScreen_, screenSize, SHADER_UNIFORM_VEC2);
    }
    if (cone_.id && locCScreen_ >= 0) {
        SetShaderValue(cone_, locCScreen_, screenSize, SHADER_UNIFORM_VEC2);
    }
    return true;
}

void Renderer::destroyFrameBuffers() {
    for (int i = 0; i < BLOOM_LEVELS; ++i) destroyColorTarget(bloom_[i]);
    destroyColorTarget(ssaoBlur_);
    destroyColorTarget(ssaoRaw_);
    destroyDepthCopy(depthCopy_);
    if (finalTarget_.id) UnloadRenderTexture(finalTarget_);
    finalTarget_ = RenderTexture2D{};
    destroyColorTarget(hdrFrame_);
    destroyMsaaTarget(msaa_);
}

bool Renderer::createShadowBuffers(std::string* error) {
    auto fail = [&](const std::string& text) {
        if (error) *error = text;
        return false;
    };
    shadowSize_[0] = std::clamp(settings_.shadowResolution, 512, 4096);
    shadowSize_[1] = std::max(512, shadowSize_[0] / 2);

    for (int k = 0; k < 2; ++k) {
        shadowFbo_[k] = rlLoadFramebuffer();
        if (shadowFbo_[k] == 0) return fail("Failed to create shadow map framebuffer.");
        rlEnableFramebuffer(shadowFbo_[k]);
        shadowDepth_[k] = rlLoadTextureDepth(shadowSize_[k], shadowSize_[k], false);
        rlFramebufferAttach(shadowFbo_[k], shadowDepth_[k], RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        const bool ok = rlFramebufferComplete(shadowFbo_[k]);
        rlDisableFramebuffer();
        setupDepthOnlyFbo(shadowFbo_[k], shadowDepth_[k]);
        if (!ok) return fail("Shadow map framebuffer is incomplete.");
    }

    if (scene_.id) {
        const float t0 = 1.0f / static_cast<float>(shadowSize_[0]);
        const float t1 = 1.0f / static_cast<float>(shadowSize_[1]);
        if (locShadowTexel_ >= 0) SetShaderValue(scene_, locShadowTexel_, &t0, SHADER_UNIFORM_FLOAT);
        if (locShadowTexelFar_ >= 0) SetShaderValue(scene_, locShadowTexelFar_, &t1, SHADER_UNIFORM_FLOAT);
    }
    return true;
}

void Renderer::destroyShadowBuffers() {
    for (int k = 0; k < 2; ++k) {
        if (shadowFbo_[k]) rlUnloadFramebuffer(shadowFbo_[k]);
        if (shadowDepth_[k]) rlUnloadTexture(shadowDepth_[k]);
        shadowFbo_[k] = 0;
        shadowDepth_[k] = 0;
        shadowSize_[k] = 0;
    }
}

bool Renderer::start(const RendererSettings& settings, std::string* error) {
    settings_ = settings;
    auto fail = [&](const std::string& text) {
        if (error) *error = text;
        return false;
    };

    const std::string dir = settings_.shaderDir;
    auto loadShader = [&](const char* vs, const char* fs, const char* name) -> Shader {
        Shader s = LoadShader((dir + "/" + vs).c_str(), (dir + "/" + fs).c_str());
        if (s.id == 0 || s.id == rlGetShaderIdDefault()) {
            if (error) *error = std::string("Shader \"") + name + "\" in \"" + dir + "\" failed to load.";
            return Shader{};
        }
        return s;
    };

    scene_ = loadShader("scene.vs", "scene.fs", "scene");
    if (!scene_.id) return false;
    depth_ = loadShader("depth.vs", "depth.fs", "depth");
    if (!depth_.id) return false;
    soft_ = loadShader("soft.vs", "soft.fs", "soft");
    if (!soft_.id) return false;
    cone_ = loadShader("cone.vs", "cone.fs", "cone");
    if (!cone_.id) return false;
    ssao_ = loadShader("fullscreen.vs", "ssao.fs", "ssao");
    if (!ssao_.id) return false;
    ssaoBlurShader_ = loadShader("fullscreen.vs", "ssao_soft.fs", "ssao_soft");
    if (!ssaoBlurShader_.id) return false;
    ssaoApply_ = loadShader("fullscreen.vs", "ssao_apply.fs", "ssao_apply");
    if (!ssaoApply_.id) return false;
    bloomDown_ = loadShader("fullscreen.vs", "bloom_down.fs", "bloom_down");
    if (!bloomDown_.id) return false;
    bloomUp_ = loadShader("fullscreen.vs", "bloom_up.fs", "bloom_up");
    if (!bloomUp_.id) return false;
    post_ = loadShader("fullscreen.vs", "postprocess.fs", "postprocess");
    if (!post_.id) return false;
    sky_ = loadShader("fullscreen.vs", "sky.fs", "sky");
    if (!sky_.id) return false;

    // Uniforms: Scene & Depth
    locViewProj_ = GetShaderLocation(scene_, "viewProjection");
    locLightDir_ = GetShaderLocation(scene_, "lightDirection");
    locLightColor_ = GetShaderLocation(scene_, "lightColor");
    locSky_ = GetShaderLocation(scene_, "skyColor");
    locGround_ = GetShaderLocation(scene_, "groundColor");
    locEye_ = GetShaderLocation(scene_, "eyePosition");
    locFogColor_ = GetShaderLocation(scene_, "fogColor");
    locFogDensity_ = GetShaderLocation(scene_, "fogDensity");
    locLightVP_ = GetShaderLocation(scene_, "lightViewProjection");
    locShadowMap_ = GetShaderLocation(scene_, "shadowMap");
    locShadowTexel_ = GetShaderLocation(scene_, "shadowTexel");
    locShadowWorldTexel_ = GetShaderLocation(scene_, "shadowWorldTexel");
    locLightVPFar_ = GetShaderLocation(scene_, "lightViewProjectionFar");
    locShadowMapFar_ = GetShaderLocation(scene_, "shadowMapFar");
    locShadowTexelFar_ = GetShaderLocation(scene_, "shadowTexelFar");
    locShadowWorldTexelFar_ = GetShaderLocation(scene_, "shadowWorldTexelFar");
    locDistantShadowsOn_ = GetShaderLocation(scene_, "farShadowEnabled");
    locDepthLightVP_ = GetShaderLocation(depth_, "lightViewProjection");
    locThermal_ = GetShaderLocation(scene_, "thermal");
    locFlashlightPos_ = GetShaderLocation(scene_, "flashlightPos");
    locFlashlightDir_ = GetShaderLocation(scene_, "flashlightDir");
    locFlashlightStrength_ = GetShaderLocation(scene_, "flashlightStrength");
    locLightCount_ = GetShaderLocation(scene_, "pointLightCount");
    locLightPosRadius_ = GetShaderLocation(scene_, "pointLightPosRadius");
    locLightColorPoint_ = GetShaderLocation(scene_, "pointLightColor");
    locEnemyLightCount_ = GetShaderLocation(scene_, "enemyLightCount");
    locEnemyLightPosRange_ = GetShaderLocation(scene_, "enemyLightPosRange");
    locEnemyLightDirStrength_ = GetShaderLocation(scene_, "enemyLightDirStrength");
    locEnemyLightColor_ = GetShaderLocation(scene_, "enemyLightColor");
    locWeaponInv_ = GetShaderLocation(scene_, "weaponInvMatrix");
    locWeaponPatternOn_ = GetShaderLocation(scene_, "weaponCamoEnabled");
    locSkinTime_ = GetShaderLocation(scene_, "skinTime");
    locSkinHeat_ = GetShaderLocation(scene_, "skinHeat");
    locSkinTier_ = GetShaderLocation(scene_, "skinLevel");
    locSkinAim_ = GetShaderLocation(scene_, "skinAim");
    if (locViewProj_ < 0 || locLightVP_ < 0 || locDepthLightVP_ < 0) {
        return fail("Scene shader is missing expected uniforms.");
    }

    SetShaderValue(scene_, locLightDir_, &LIGHT_DIRECTION, SHADER_UNIFORM_VEC3);
    SetShaderValue(scene_, locLightColor_, LIGHT_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(scene_, locSky_, SKY_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(scene_, locGround_, GROUND_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(scene_, locFogColor_, FOG_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(scene_, locFogDensity_, &FOG_DENSITY, SHADER_UNIFORM_FLOAT);

    // Uniforms: Soft Particles
    locSViewProj_ = GetShaderLocation(soft_, "viewProjection");
    locSInv_ = GetShaderLocation(soft_, "invViewProjection");
    locSEye_ = GetShaderLocation(soft_, "eyePosition");
    locSDepth_ = GetShaderLocation(soft_, "depthMap");
    locSScreen_ = GetShaderLocation(soft_, "screenSize");
    locSLight_ = GetShaderLocation(soft_, "lightDirection");
    locSLightColor_ = GetShaderLocation(soft_, "lightColor");
    locSSky_ = GetShaderLocation(soft_, "skyColor");
    locSGround_ = GetShaderLocation(soft_, "groundColor");
    locSFog_ = GetShaderLocation(soft_, "fogColor");
    locSFogDensity_ = GetShaderLocation(soft_, "fogDensity");
    locSThermal_ = GetShaderLocation(soft_, "thermal");
    if (locSViewProj_ < 0 || locSInv_ < 0 || locSDepth_ < 0) {
        return fail("Soft particle shader is missing expected uniforms.");
    }
    SetShaderValue(soft_, locSLight_, &LIGHT_DIRECTION, SHADER_UNIFORM_VEC3);
    SetShaderValue(soft_, locSLightColor_, LIGHT_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(soft_, locSSky_, SKY_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(soft_, locSGround_, GROUND_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(soft_, locSFog_, FOG_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(soft_, locSFogDensity_, &FOG_DENSITY, SHADER_UNIFORM_FLOAT);

    // Uniforms: Volumetric Light Cones
    locCViewProj_ = GetShaderLocation(cone_, "viewProjection");
    locCInv_ = GetShaderLocation(cone_, "invViewProjection");
    locCEye_ = GetShaderLocation(cone_, "eyePosition");
    locCDepth_ = GetShaderLocation(cone_, "depthMap");
    locCScreen_ = GetShaderLocation(cone_, "screenSize");
    if (locCViewProj_ < 0 || locCInv_ < 0 || locCDepth_ < 0) {
        return fail("Light cone shader is missing expected uniforms.");
    }

    // Uniforms: SSAO, Bloom, Post-processing
    locSsaoDepth_ = GetShaderLocation(ssao_, "depthMap");
    locSsaoVP_ = GetShaderLocation(ssao_, "viewProjection");
    locSsaoInvVP_ = GetShaderLocation(ssao_, "invViewProjection");
    locSsaoEye_ = GetShaderLocation(ssao_, "eyePosition");
    locSsaoTexel_ = GetShaderLocation(ssao_, "texelSize");
    locSsaoBlurMap_ = GetShaderLocation(ssaoBlurShader_, "ssaoMap");
    locSsaoBlurDepth_ = GetShaderLocation(ssaoBlurShader_, "depthMap");
    locSsaoBlurTexel_ = GetShaderLocation(ssaoBlurShader_, "texelSize");
    locSsaoApplyMap_ = GetShaderLocation(ssaoApply_, "ssaoMap");
    locBloomDownSrc_ = GetShaderLocation(bloomDown_, "sourceTex");
    locBloomDownTexel_ = GetShaderLocation(bloomDown_, "texelSize");
    locBloomDownFirst_ = GetShaderLocation(bloomDown_, "firstPass");
    locBloomUpSrc_ = GetShaderLocation(bloomUp_, "sourceTex");
    locBloomUpTexel_ = GetShaderLocation(bloomUp_, "texelSize");
    locPostHdr_ = GetShaderLocation(post_, "hdrTex");
    locPostBloom_ = GetShaderLocation(post_, "bloomTex");
    locPostBloomStrength_ = GetShaderLocation(post_, "bloomStrength");
    locPostToneMapping_ = GetShaderLocation(post_, "toneMapping");
    locPostBrightness_ = GetShaderLocation(post_, "brightness");
    locSkyInvVP_ = GetShaderLocation(sky_, "invViewProjection");
    locSkyLight_ = GetShaderLocation(sky_, "lightDirection");
    locSkyHorizon_ = GetShaderLocation(sky_, "horizonColor");
    locSkyZenith_ = GetShaderLocation(sky_, "zenithColor");
    locSkySun_ = GetShaderLocation(sky_, "sunColor");
    locSkyCloud_ = GetShaderLocation(sky_, "cloudColor");
    locSkyCloudShadow_ = GetShaderLocation(sky_, "cloudShadow");
    locSkyCover_ = GetShaderLocation(sky_, "cloudCoverage");
    locSkySunStrength_ = GetShaderLocation(sky_, "sunStrength");

    // Upload the six primitive shapes to the GPU.
    shapes_[static_cast<int>(Shape::Box)] = GenMeshCube(1.0f, 1.0f, 1.0f);
    shapes_[static_cast<int>(Shape::Cylinder)] = createCylinderMesh(16);
    shapes_[static_cast<int>(Shape::Wedge)] = createWedgeMesh();
    shapes_[static_cast<int>(Shape::Bevel)] = createBevelMesh(0.08f);
    shapes_[static_cast<int>(Shape::Cone)] = createConeShapeMesh(16, 0.0f);
    shapes_[static_cast<int>(Shape::Frustum)] = createConeShapeMesh(16, 0.25f);
    for (int f = 0; f < SHAPE_COUNT; ++f) {
        if (shapes_[f].vaoId == 0) return fail("Failed to upload a primitive shape mesh to the GPU.");
    }
    softCube_ = GenMeshCube(1.0f, 1.0f, 1.0f);
    if (softCube_.vaoId == 0) return fail("Failed to create soft particle cube mesh.");
    coneMesh_ = createConeMesh(14);
    if (coneMesh_.vaoId == 0) return fail("Failed to create light cone mesh.");
    fullscreenVao_ = createFullscreenVao();

    if (!createFrameBuffers(error)) return false;
    if (!createShadowBuffers(error)) return false;
    return true;
}

bool Renderer::update(const RendererSettings& next, std::string* error) {
    const bool frameChanged = next.width != settings_.width || next.height != settings_.height ||
                              next.msaa != settings_.msaa ||
                              next.renderScalePercent != settings_.renderScalePercent;
    const bool shadowChanged = next.shadowResolution != settings_.shadowResolution;
    settings_ = next;
    if (frameChanged) {
        destroyFrameBuffers();
        if (!createFrameBuffers(error)) return false;
    }
    if (shadowChanged) {
        destroyShadowBuffers();
        if (!createShadowBuffers(error)) return false;
    }
    return true;
}

void Renderer::shutdown() {
    destroyFullscreenVao(fullscreenVao_);
    if (coneBuffer_) rlUnloadVertexBuffer(coneBuffer_);
    coneBuffer_ = 0;
    coneCapacity_ = 0;
    if (coneMesh_.vaoId) UnloadMesh(coneMesh_);
    coneMesh_ = Mesh{};
    if (softBuffer_) rlUnloadVertexBuffer(softBuffer_);
    softBuffer_ = 0;
    softCapacity_ = 0;
    if (softCube_.vaoId) UnloadMesh(softCube_);
    softCube_ = Mesh{};
    for (int f = 0; f < SHAPE_COUNT; ++f) {
        if (instanceBuffers_[f]) rlUnloadVertexBuffer(instanceBuffers_[f]);
        instanceBuffers_[f] = 0;
        instanceCapacities_[f] = 0;
        if (shapes_[f].vaoId) UnloadMesh(shapes_[f]);
        shapes_[f] = Mesh{};
    }
    auto release = [](Shader& s) {
        if (s.id) UnloadShader(s);
        s = Shader{};
    };
    release(cone_);
    release(soft_);
    release(sky_);
    release(post_);
    release(bloomUp_);
    release(bloomDown_);
    release(ssaoApply_);
    release(ssaoBlurShader_);
    release(ssao_);
    release(depth_);
    release(scene_);
    destroyColorTarget(skinPreviewHdr_);
    destroyColorTarget(skinBannerHdr_);
    destroyMsaaTarget(accessoryPreviewMsaa_);
    destroyColorTarget(accessoryPreviewHdr_);
    accessoryPreviewChecksum_ = 0;
    accessoryPreviewBrightness_ = -1.0f;
    for (auto& [k, v] : skinPreviews_) destroyColorTarget(v.srgb);
    skinPreviews_.clear();
    skinPreviewIds_.clear();
    destroyShadowBuffers();
    destroyFrameBuffers();
}

void Renderer::updateSkinPreviews(const std::vector<SkinPreviewRequest>& requests, float skinTime,
                                  float skinHeat, float skinTier) {
    if (!scene_.id || !post_.id || !fullscreenVao_ || requests.empty()) return;

    constexpr int SKIN_W = 256;
    constexpr int SKIN_H = 144;
    const float brightness = std::clamp(settings_.brightness, 0.5f, 1.5f);

    std::vector<const SkinPreviewRequest*> work;
    work.reserve(requests.size());
    for (const SkinPreviewRequest& w : requests) {
        const auto it = skinPreviews_.find(w.id);
        const bool isNew = it == skinPreviews_.end() || it->second.srgb.fbo == 0;
        const bool changed = !isNew && (it->second.color != w.color || it->second.kind != w.kind ||
                                        std::fabs(it->second.brightness - brightness) > 1.0e-4f);
        if (isNew || changed || w.animated) work.push_back(&w);
    }
    if (work.empty()) return;

    // Player profile: banners are wider (4:1) and viewed flat from the front.
    constexpr int BANNER_W = 512;
    constexpr int BANNER_H = 128;
    bool needsTile = false, needsBanner = false;
    for (const SkinPreviewRequest* w : work) (w->banner ? needsBanner : needsTile) = true;
    if (needsTile && skinPreviewHdr_.fbo == 0) {
        skinPreviewHdr_ = createColorTarget(SKIN_W, SKIN_H, true);
        if (skinPreviewHdr_.fbo == 0) return;
    }
    if (needsBanner && skinBannerHdr_.fbo == 0) {
        skinBannerHdr_ = createColorTarget(BANNER_W, BANNER_H, true);
        if (skinBannerHdr_.fbo == 0) return;
    }

    rlDrawRenderBatchActive();

    // A real 3D weapon face (+X side in weapon space: Z horizontal, Y vertical, 1:1 scale in meters),
    // slightly tilted and viewed in perspective so Gold/Chrome/Diamond/Titanium/Steel show their true sheen.
    const Vector3 camPos{0.185f, -0.024f, -0.018f};
    const Matrix view = MatrixLookAt(camPos, Vector3{0.01f, 0.0f, 0.0f}, Vector3{0.0f, 1.0f, 0.0f});
    const Matrix proj = MatrixPerspective(40.0f * DEG2RAD, static_cast<float>(SKIN_W) / static_cast<float>(SKIN_H), 0.02f, 5.0f);
    const Matrix viewProj = MatrixMultiply(view, proj);
    // Banner: same surface nearly frontal, close enough that a ~28 x 7 cm patch fills the frame
    // (same pattern density as on the weapon); the plate itself is larger than the patch.
    const Vector3 bannerCamPos{0.185f, -0.010f, -0.008f};
    const Matrix bannerView = MatrixLookAt(bannerCamPos, Vector3{0.01f, 0.0f, 0.0f}, Vector3{0.0f, 1.0f, 0.0f});
    const Matrix bannerProj =
        MatrixPerspective(22.6f * DEG2RAD, static_cast<float>(BANNER_W) / static_cast<float>(BANNER_H), 0.02f, 5.0f);
    const Matrix bannerViewProj = MatrixMultiply(bannerView, bannerProj);
    const Matrix shadowOff = MatrixTranslate(100.0f, 100.0f, 100.0f);

    const Vector3 lightDir = Vector3Normalize(Vector3{-0.76f, -0.54f, 0.36f});
    const float lightColor[3] = {0.78f, 0.76f, 0.72f};
    const float skyColor[3] = {0.30f, 0.33f, 0.38f};
    const float groundColor[3] = {0.13f, 0.12f, 0.11f};
    const float fogColor[3] = {0.0f, 0.0f, 0.0f};
    const float zeroFloat = 0.0f;
    const float oneFloat = 1.0f;
    const Vector3 zeroVec{0.0f, 0.0f, 0.0f};
    const Vector3 forwardVec{0.0f, 0.0f, 1.0f};

    // Subtle workshop rim light for crisp metal & polymer highlights without overexposure.
    FrameEffects studioEffects;
    studioEffects.lightCount = 1;
    studioEffects.lights[0].pos = {0.26f, 0.12f, 0.14f};
    studioEffects.lights[0].color[0] = 0.36f;
    studioEffects.lights[0].color[1] = 0.33f;
    studioEffects.lights[0].color[2] = 0.28f;
    studioEffects.lights[0].radius = 1.8f;

    const Matrix ident = MatrixIdentity();
    const float sHeat = std::clamp(skinHeat, 0.0f, 1.0f);
    const float sTier = std::clamp(skinTier, 0.0f, 1.0f);
    const Mat4 plateTransform = scaling({0.02f, 0.16f, 0.28f});
    const Mat4 bannerTransform = scaling({0.02f, 0.30f, 0.90f});
    std::vector<Instance> single(1);

    blendOffNoDepth();
    rlEnableBackfaceCulling();
    rlSetCullFace(RL_CULL_FACE_BACK);

    for (const SkinPreviewRequest* w : work) {
        // Tile (256x144) or Banner (512x128): own target, own camera, otherwise identical path.
        const int targetW = w->banner ? BANNER_W : SKIN_W;
        const int targetH = w->banner ? BANNER_H : SKIN_H;
        const ColorTarget& hdr = w->banner ? skinBannerHdr_ : skinPreviewHdr_;
        const Matrix& currentViewProj = w->banner ? bannerViewProj : viewProj;
        const Vector3& currentCamPos = w->banner ? bannerCamPos : camPos;
        SkinPreviewTarget& target = skinPreviews_[w->id];
        if (target.srgb.fbo == 0) {
            target.srgb = createColorTarget(targetW, targetH, false);
            if (target.srgb.fbo == 0) continue;
            skinPreviewIds_[w->id] = target.srgb.texture;
        }
        target.color = w->color;
        target.kind = w->kind;
        target.brightness = brightness;

        // 1. Real scene.fs pass into the HDR intermediate target.
        single[0] = makeInstance(w->banner ? bannerTransform : plateTransform, w->color, w->kind, Shape::Box);
        uploadInstances(single, 0);

        bindFbo(hdr.fbo, targetW, targetH);
        rlEnableShader(scene_.id);
        rlSetUniform(locLightDir_, &lightDir, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locLightColor_, lightColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locSky_, skyColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locGround_, groundColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFogColor_, fogColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFogDensity_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniformMatrix(locViewProj_, currentViewProj);
        rlSetUniformMatrix(locLightVP_, shadowOff);
        rlSetUniformMatrix(locLightVPFar_, shadowOff);
        if (locDistantShadowsOn_ >= 0) rlSetUniform(locDistantShadowsOn_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locEye_, &currentCamPos, RL_SHADER_UNIFORM_VEC3, 1);

        rlActiveTextureSlot(SHADOW_TEX_SLOT);
        rlEnableTexture(shadowDepth_[0]);
        int slotNear = SHADOW_TEX_SLOT;
        rlSetUniform(locShadowMap_, &slotNear, RL_SHADER_UNIFORM_INT, 1);
        if (locShadowMapFar_ >= 0) {
            rlActiveTextureSlot(SHADOW_FAR_SLOT);
            rlEnableTexture(shadowDepth_[1]);
            int slotFar = SHADOW_FAR_SLOT;
            rlSetUniform(locShadowMapFar_, &slotFar, RL_SHADER_UNIFORM_INT, 1);
        }

        rlSetUniform(locThermal_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locFlashlightPos_, &zeroVec, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFlashlightDir_, &forwardVec, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFlashlightStrength_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        uploadPointLights(&studioEffects, true);
        uploadEnemyLights(nullptr, false);
        if (locWeaponPatternOn_ >= 0) rlSetUniform(locWeaponPatternOn_, &oneFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locWeaponInv_ >= 0) rlSetUniformMatrix(locWeaponInv_, ident);
        if (locSkinTime_ >= 0) rlSetUniform(locSkinTime_, &skinTime, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinHeat_ >= 0) rlSetUniform(locSkinHeat_, &sHeat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinTier_ >= 0) rlSetUniform(locSkinTier_, &sTier, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinAim_ >= 0) rlSetUniform(locSkinAim_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);

        drawInstances(false);
        rlDisableShader();

        // 2. Identical ACES tone mapping & gamma (postprocess.fs) into the final sRGB tile image.
        bindFbo(target.srgb.fbo, targetW, targetH);
        rlEnableShader(post_.id);
        int slotA = POST_TEX_A;
        int slotB = POST_TEX_B;
        rlActiveTextureSlot(POST_TEX_A);
        rlEnableTexture(hdr.texture);
        rlSetUniform(locPostHdr_, &slotA, RL_SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(POST_TEX_B);
        rlEnableTexture(hdr.texture);
        rlSetUniform(locPostBloom_, &slotB, RL_SHADER_UNIFORM_INT, 1);
        rlSetUniform(locPostBloomStrength_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locPostToneMapping_, &oneFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locPostBrightness_, &brightness, RL_SHADER_UNIFORM_FLOAT, 1);
        drawFullscreenTriangle(fullscreenVao_);
        rlDisableShader();
    }

    rlActiveTextureSlot(POST_TEX_B);
    rlDisableTexture();
    rlActiveTextureSlot(POST_TEX_A);
    rlDisableTexture();
    rlActiveTextureSlot(SHADOW_FAR_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(SHADOW_TEX_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlDisableFramebuffer();
    blendAlphaWithDepth();
}

bool Renderer::needsAccessoryPreviews(std::uint64_t valuesChecksum) const {
    if (!scene_.id || !post_.id || !fullscreenVao_) return false;
    const float brightness = std::clamp(settings_.brightness, 0.5f, 1.5f);
    return accessoryPreviewChecksum_ != valuesChecksum ||
           std::fabs(accessoryPreviewBrightness_ - brightness) > 1.0e-4f;
}

void Renderer::updateAccessoryPreviews(const std::vector<AccessoryPreviewRequest>& requests, std::uint64_t valuesChecksum) {
    if (!scene_.id || !post_.id || !fullscreenVao_ || requests.empty()) return;

    constexpr int ACC_W = 256;
    constexpr int ACC_H = 192;
    constexpr float ACC_ASPECT = static_cast<float>(ACC_W) / static_cast<float>(ACC_H);
    constexpr float FOV_DEG = 30.0f;
    const float brightness = std::clamp(settings_.brightness, 0.5f, 1.5f);

    if (accessoryPreviewMsaa_.fbo == 0) {
        const int desiredSamples = std::clamp(settings_.msaa, 1, 4);
        accessoryPreviewMsaa_ = createMsaaTarget(ACC_W, ACC_H, desiredSamples, true);
        if (accessoryPreviewMsaa_.fbo == 0 && desiredSamples > 1) {
            accessoryPreviewMsaa_ = createMsaaTarget(ACC_W, ACC_H, 1, true);
        }
        if (accessoryPreviewMsaa_.fbo == 0) return;
    }
    if (accessoryPreviewHdr_.fbo == 0) {
        accessoryPreviewHdr_ = createColorTarget(ACC_W, ACC_H, true);
        if (accessoryPreviewHdr_.fbo == 0) return;
    }

    rlDrawRenderBatchActive();

    const Matrix shadowOff = MatrixTranslate(100.0f, 100.0f, 100.0f);
    const Matrix ident = MatrixIdentity();
    const float lightColor[3] = {1.08f, 1.04f, 0.98f};
    const float skyColor[3] = {0.42f, 0.46f, 0.55f};
    const float groundColor[3] = {0.20f, 0.19f, 0.18f};
    const float fogColor[3] = {0.0f, 0.0f, 0.0f};
    const float zeroFloat = 0.0f;
    const float oneFloat = 1.0f;
    const Vector3 zeroVec{0.0f, 0.0f, 0.0f};
    const Vector3 forwardVec{0.0f, 0.0f, 1.0f};
    const float tanHalfY = std::tan(0.5f * FOV_DEG * DEG2RAD);
    const float tanHalfX = tanHalfY * ACC_ASPECT;
    constexpr float FRAME_FILL = 0.78f;

    for (const AccessoryPreviewRequest& w : requests) {
        if (w.key.empty() || w.instances.empty()) continue;

        SkinPreviewTarget& target = skinPreviews_[w.key];
        if (target.srgb.fbo == 0) {
            target.srgb = createColorTarget(ACC_W, ACC_H, false);
            if (target.srgb.fbo == 0) continue;
            skinPreviewIds_[w.key] = target.srgb.texture;
        }
        target.color = w.color;
        target.kind = InstanceKind::Warm;
        target.brightness = brightness;

        // Compute tight camera-space framing from all 8 corners of every 3D part so wide & tall items
        // alike sit centered and cleanly framed inside the 256x192 thumbnail.
        const float yaw = w.yawDeg * DEG2RAD;
        const float pitch = w.pitchDeg * DEG2RAD;
        const Vec3 dir{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
        Vec3 right = cross(Vec3{0.0f, 1.0f, 0.0f}, dir);
        right = length(right) > 1.0e-4f ? normalized(right) : Vec3{1.0f, 0.0f, 0.0f};
        const Vec3 camUp = normalized(cross(dir, right));

        std::vector<Vec3> corners;
        corners.reserve(w.instances.size() * 8);
        float minU = 1.0e9f, maxU = -1.0e9f;
        float minV = 1.0e9f, maxV = -1.0e9f;
        float maxD = -1.0e9f;
        for (const Instance& inst : w.instances) {
            Mat4 m;
            std::memcpy(m.m, inst.transform, sizeof(m.m));
            for (int cx = 0; cx < 2; ++cx) {
                for (int cy = 0; cy < 2; ++cy) {
                    for (int cz = 0; cz < 2; ++cz) {
                        const Vec3 pt = transformPoint(m, {cx ? 0.5f : -0.5f, cy ? 0.5f : -0.5f, cz ? 0.5f : -0.5f});
                        corners.push_back(pt);
                        const Vec3 rel = pt - w.center;
                        const float u = dot(rel, right);
                        const float v = dot(rel, camUp);
                        const float d = dot(rel, dir);
                        minU = std::min(minU, u);
                        maxU = std::max(maxU, u);
                        minV = std::min(minV, v);
                        maxV = std::max(maxV, v);
                        maxD = std::max(maxD, d);
                    }
                }
            }
        }
        const float midU = 0.5f * (minU + maxU);
        const float midV = 0.5f * (minV + maxV);
        const Vec3 lookTarget = w.center + right * midU + camUp * midV;

        float dist = 0.14f;
        for (const Vec3& pt : corners) {
            const Vec3 rel = pt - lookTarget;
            const float u = std::fabs(dot(rel, right));
            const float v = std::fabs(dot(rel, camUp));
            const float d = dot(rel, dir);
            dist = std::max(dist, d + u / (FRAME_FILL * tanHalfX));
            dist = std::max(dist, d + v / (FRAME_FILL * tanHalfY));
        }
        const Vec3 eye = lookTarget + dir * dist;
        const float maxSpan = std::max({maxU - minU, maxV - minV, std::fabs(maxD) * 2.0f, 0.05f});
        const float nearPlane = std::max(0.01f, dist - maxSpan * 2.0f);
        const float farPlane = dist + maxSpan * 4.0f;

        const Vector3 camPos{eye.x, eye.y, eye.z};
        const Vector3 camTgt{lookTarget.x, lookTarget.y, lookTarget.z};
        const Matrix view = MatrixLookAt(camPos, camTgt, Vector3{0.0f, 1.0f, 0.0f});
        const Matrix proj = MatrixPerspective(FOV_DEG * DEG2RAD, ACC_ASPECT, nearPlane, farPlane);
        const Matrix viewProj = MatrixMultiply(view, proj);

        // Studio 2-point lighting locked to the camera orientation: warm upper-left key + crisp back-right rim.
        const Vec3 toKey = normalized(dir * 0.72f + camUp * 0.58f - right * 0.42f);
        const Vector3 lightDir{-toKey.x, -toKey.y, -toKey.z};
        FrameEffects studioEffects;
        studioEffects.lightCount = 1;
        studioEffects.lights[0].pos = lookTarget + (-dir * 0.50f + right * 0.85f + camUp * 0.55f) * (dist * 1.4f);
        studioEffects.lights[0].color[0] = 0.46f;
        studioEffects.lights[0].color[1] = 0.52f;
        studioEffects.lights[0].color[2] = 0.64f;
        studioEffects.lights[0].radius = std::max(dist * 4.0f, 1.5f);

        // 1. Render actual 3D accessory parts with depth testing & MSAA into HDR target.
        uploadInstances(w.instances, 0);
        bindFbo(accessoryPreviewMsaa_.fbo, ACC_W, ACC_H);
        blendAlphaWithDepth();
        clearColorAndDepthLinear(0.014f, 0.018f, 0.026f);
        rlEnableBackfaceCulling();
        rlSetCullFace(RL_CULL_FACE_BACK);

        rlEnableShader(scene_.id);
        rlSetUniform(locLightDir_, &lightDir, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locLightColor_, lightColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locSky_, skyColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locGround_, groundColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFogColor_, fogColor, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFogDensity_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniformMatrix(locViewProj_, viewProj);
        rlSetUniformMatrix(locLightVP_, shadowOff);
        rlSetUniformMatrix(locLightVPFar_, shadowOff);
        if (locDistantShadowsOn_ >= 0) rlSetUniform(locDistantShadowsOn_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locEye_, &camPos, RL_SHADER_UNIFORM_VEC3, 1);

        rlActiveTextureSlot(SHADOW_TEX_SLOT);
        rlEnableTexture(shadowDepth_[0]);
        int slotNear = SHADOW_TEX_SLOT;
        rlSetUniform(locShadowMap_, &slotNear, RL_SHADER_UNIFORM_INT, 1);
        if (locShadowMapFar_ >= 0) {
            rlActiveTextureSlot(SHADOW_FAR_SLOT);
            rlEnableTexture(shadowDepth_[1]);
            int slotFar = SHADOW_FAR_SLOT;
            rlSetUniform(locShadowMapFar_, &slotFar, RL_SHADER_UNIFORM_INT, 1);
        }

        rlSetUniform(locThermal_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locFlashlightPos_, &zeroVec, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFlashlightDir_, &forwardVec, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(locFlashlightStrength_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        uploadPointLights(&studioEffects, true);
        uploadEnemyLights(nullptr, false);
        if (locWeaponPatternOn_ >= 0) rlSetUniform(locWeaponPatternOn_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locWeaponInv_ >= 0) rlSetUniformMatrix(locWeaponInv_, ident);
        if (locSkinTime_ >= 0) rlSetUniform(locSkinTime_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinHeat_ >= 0) rlSetUniform(locSkinHeat_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinTier_ >= 0) rlSetUniform(locSkinTier_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinAim_ >= 0) rlSetUniform(locSkinAim_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);

        drawInstances(false);
        rlDisableShader();

        // 2. Resolve MSAA and run identical ACES tone mapping + gamma into cached sRGB texture.
        resolveMsaa(accessoryPreviewMsaa_.fbo, accessoryPreviewHdr_.fbo, ACC_W, ACC_H);
        blendOffNoDepth();
        bindFbo(target.srgb.fbo, ACC_W, ACC_H);
        rlEnableShader(post_.id);
        int slotA = POST_TEX_A;
        int slotB = POST_TEX_B;
        rlActiveTextureSlot(POST_TEX_A);
        rlEnableTexture(accessoryPreviewHdr_.texture);
        rlSetUniform(locPostHdr_, &slotA, RL_SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(POST_TEX_B);
        rlEnableTexture(accessoryPreviewHdr_.texture);
        rlSetUniform(locPostBloom_, &slotB, RL_SHADER_UNIFORM_INT, 1);
        rlSetUniform(locPostBloomStrength_, &zeroFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locPostToneMapping_, &oneFloat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(locPostBrightness_, &brightness, RL_SHADER_UNIFORM_FLOAT, 1);
        drawFullscreenTriangle(fullscreenVao_);
        rlDisableShader();
    }

    accessoryPreviewChecksum_ = valuesChecksum;
    accessoryPreviewBrightness_ = brightness;

    rlActiveTextureSlot(POST_TEX_B);
    rlDisableTexture();
    rlActiveTextureSlot(POST_TEX_A);
    rlDisableTexture();
    rlActiveTextureSlot(SHADOW_FAR_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(SHADOW_TEX_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlDisableFramebuffer();
    blendAlphaWithDepth();
}

void Renderer::uploadInstances(const std::vector<Instance>& instances, int shadowlessCount) {
    const int count = static_cast<int>(instances.size());
    lastInstances_ = count;
    const int shadowEnd = std::max(0, count - std::clamp(shadowlessCount, 0, count));

    for (int f = 0; f < SHAPE_COUNT; ++f) {
        groups_[f].clear();
        shadowCounts_[f] = 0;
        totalCounts_[f] = 0;
    }
    if (count == 0) return;

    auto add = [&](int i) {
        const Instance& inst = instances[static_cast<std::size_t>(i)];
        const int f = std::clamp(static_cast<int>(inst.shape), 0, SHAPE_COUNT - 1);
        GpuInstance g;
        std::memcpy(g.transform, inst.transform, sizeof g.transform);
        std::memcpy(g.color, inst.color, sizeof g.color);
        groups_[f].push_back(g);
    };
    for (int i = 0; i < shadowEnd; ++i) add(i);
    for (int f = 0; f < SHAPE_COUNT; ++f) shadowCounts_[f] = static_cast<int>(groups_[f].size());
    for (int i = shadowEnd; i < count; ++i) add(i);
    for (int f = 0; f < SHAPE_COUNT; ++f) {
        const int n = static_cast<int>(groups_[f].size());
        totalCounts_[f] = n;
        if (n == 0) continue;

        if (instanceBuffers_[f] == 0) {
            instanceCapacities_[f] = std::max(n + n / 2 + 64, 128);
            instanceBuffers_[f] = rlLoadVertexBuffer(nullptr, instanceCapacities_[f] * static_cast<int>(sizeof(GpuInstance)), true);

            rlEnableVertexArray(shapes_[f].vaoId);
            rlEnableVertexBuffer(instanceBuffers_[f]);
            const int stride = static_cast<int>(sizeof(GpuInstance));
            for (unsigned int col = 0; col < 4; ++col) {
                rlEnableVertexAttribute(LOC_TRANSFORM + col);
                rlSetVertexAttribute(LOC_TRANSFORM + col, 4, RL_FLOAT, false, stride,
                                     static_cast<int>(col * 4 * sizeof(float)));
                rlSetVertexAttributeDivisor(LOC_TRANSFORM + col, 1);
            }
            rlEnableVertexAttribute(LOC_COLOR);
            rlSetVertexAttribute(LOC_COLOR, 4, RL_FLOAT, false, stride, static_cast<int>(16 * sizeof(float)));
            rlSetVertexAttributeDivisor(LOC_COLOR, 1);
            rlDisableVertexBuffer();
            rlDisableVertexArray();
        } else if (n > instanceCapacities_[f]) {
            instanceCapacities_[f] = n + n / 2 + 64;
        }
        uploadBufferOrphaned(instanceBuffers_[f], instanceCapacities_[f] * static_cast<int>(sizeof(GpuInstance)),
                             groups_[f].data(), n * static_cast<int>(sizeof(GpuInstance)));
    }
}

void Renderer::drawInstances(bool depthOnly) {
    for (int f = 0; f < SHAPE_COUNT; ++f) {
        const int n = depthOnly ? shadowCounts_[f] : totalCounts_[f];
        if (n <= 0) continue;
        rlEnableVertexArray(shapes_[f].vaoId);
        rlDrawVertexArrayElementsInstanced(0, shapes_[f].triangleCount * 3, nullptr, n);
        rlDisableVertexArray();
    }
}

void Renderer::uploadPointLights(const FrameEffects* effects, bool allowed) {
    int n = (allowed && effects) ? std::clamp(effects->lightCount, 0, MAX_LIGHTS) : 0;
    lastLights_ = n;
    if (locLightCount_ >= 0) rlSetUniform(locLightCount_, &n, RL_SHADER_UNIFORM_INT, 1);
    if (n <= 0) return;
    float posRadius[MAX_LIGHTS * 4] = {};
    float color[MAX_LIGHTS * 4] = {};
    for (int i = 0; i < n; ++i) {
        const PointLight& l = effects->lights[i];
        posRadius[i * 4 + 0] = l.pos.x;
        posRadius[i * 4 + 1] = l.pos.y;
        posRadius[i * 4 + 2] = l.pos.z;
        posRadius[i * 4 + 3] = std::max(l.radius, 0.1f);
        color[i * 4 + 0] = l.color[0];
        color[i * 4 + 1] = l.color[1];
        color[i * 4 + 2] = l.color[2];
        color[i * 4 + 3] = 1.0f;
    }
    if (locLightPosRadius_ >= 0) rlSetUniform(locLightPosRadius_, posRadius, RL_SHADER_UNIFORM_VEC4, n);
    if (locLightColorPoint_ >= 0) rlSetUniform(locLightColorPoint_, color, RL_SHADER_UNIFORM_VEC4, n);
}

void Renderer::uploadEnemyLights(const FrameEffects* effects, bool allowed) {
    int n = (allowed && effects) ? std::clamp(effects->enemyLightCount, 0, MAX_ENEMY_LIGHTS) : 0;
    if (locEnemyLightCount_ >= 0) rlSetUniform(locEnemyLightCount_, &n, RL_SHADER_UNIFORM_INT, 1);
    if (n <= 0) return;
    float posRange[MAX_ENEMY_LIGHTS * 4] = {};
    float dirStrength[MAX_ENEMY_LIGHTS * 4] = {};
    float colorCos[MAX_ENEMY_LIGHTS * 4] = {};
    for (int i = 0; i < n; ++i) {
        const EnemyLight& g = effects->enemyLights[i];
        const Vec3 dir = normalized(g.dir);
        posRange[i * 4 + 0] = g.pos.x;
        posRange[i * 4 + 1] = g.pos.y;
        posRange[i * 4 + 2] = g.pos.z;
        posRange[i * 4 + 3] = std::max(g.range, 1.0f);
        dirStrength[i * 4 + 0] = dir.x;
        dirStrength[i * 4 + 1] = dir.y;
        dirStrength[i * 4 + 2] = dir.z;
        dirStrength[i * 4 + 3] = std::max(g.strength, 0.0f);
        colorCos[i * 4 + 0] = g.color[0];
        colorCos[i * 4 + 1] = g.color[1];
        colorCos[i * 4 + 2] = g.color[2];
        colorCos[i * 4 + 3] = std::clamp(g.outerCos, 0.50f, 0.98f);
    }
    if (locEnemyLightPosRange_ >= 0) rlSetUniform(locEnemyLightPosRange_, posRange, RL_SHADER_UNIFORM_VEC4, n);
    if (locEnemyLightDirStrength_ >= 0) rlSetUniform(locEnemyLightDirStrength_, dirStrength, RL_SHADER_UNIFORM_VEC4, n);
    if (locEnemyLightColor_ >= 0) rlSetUniform(locEnemyLightColor_, colorCos, RL_SHADER_UNIFORM_VEC4, n);
}

void Renderer::computeAndApplySsao(const CameraData& camera, const Matrix& viewProj) {
    rlDrawRenderBatchActive();
    blendOffNoDepth();

    // 1. Compute SSAO at half 3D resolution.
    bindFbo(ssaoRaw_.fbo, ssaoRaw_.width, ssaoRaw_.height);
    rlEnableShader(ssao_.id);
    rlSetUniformMatrix(locSsaoVP_, viewProj);
    rlSetUniformMatrix(locSsaoInvVP_, MatrixInvert(viewProj));
    const Vector3 eye = toRaylib(camera.eye);
    rlSetUniform(locSsaoEye_, &eye, RL_SHADER_UNIFORM_VEC3, 1);
    const float texelDepth[2] = {1.0f / static_cast<float>(depthCopy_.width), 1.0f / static_cast<float>(depthCopy_.height)};
    rlSetUniform(locSsaoTexel_, texelDepth, RL_SHADER_UNIFORM_VEC2, 1);
    rlActiveTextureSlot(DEPTH_TEX_SLOT);
    rlEnableTexture(depthCopy_.texture);
    int slotDepth = DEPTH_TEX_SLOT;
    rlSetUniform(locSsaoDepth_, &slotDepth, RL_SHADER_UNIFORM_INT, 1);
    drawFullscreenTriangle(fullscreenVao_);

    // 2. Edge-aware blur.
    bindFbo(ssaoBlur_.fbo, ssaoBlur_.width, ssaoBlur_.height);
    rlEnableShader(ssaoBlurShader_.id);
    const float texelSsao[2] = {1.0f / static_cast<float>(ssaoRaw_.width), 1.0f / static_cast<float>(ssaoRaw_.height)};
    rlSetUniform(locSsaoBlurTexel_, texelSsao, RL_SHADER_UNIFORM_VEC2, 1);
    rlActiveTextureSlot(POST_TEX_A);
    rlEnableTexture(ssaoRaw_.texture);
    int slotA = POST_TEX_A;
    rlSetUniform(locSsaoBlurMap_, &slotA, RL_SHADER_UNIFORM_INT, 1);
    rlSetUniform(locSsaoBlurDepth_, &slotDepth, RL_SHADER_UNIFORM_INT, 1);
    drawFullscreenTriangle(fullscreenVao_);

    // 3. Apply multiplicatively onto the already-drawn world in msaa_ (before smoke and weapon).
    bindFbo(msaa_.fbo, width3d_, height3d_);
    blendMultiplyNoDepth();
    rlEnableShader(ssaoApply_.id);
    rlActiveTextureSlot(POST_TEX_A);
    rlEnableTexture(ssaoBlur_.texture);
    rlSetUniform(locSsaoApplyMap_, &slotA, RL_SHADER_UNIFORM_INT, 1);
    drawFullscreenTriangle(fullscreenVao_);

    rlActiveTextureSlot(POST_TEX_A);
    rlDisableTexture();
    rlActiveTextureSlot(DEPTH_TEX_SLOT);
    rlDisableTexture();
    rlDisableShader();
    blendAlphaWithDepth();
}

void Renderer::computeBloom() {
    blendOffNoDepth();

    // Downsample: hdrFrame_ -> bloom_[0] (with threshold) -> bloom_[1] -> ... -> bloom_[BLOOM_LEVELS-1]
    rlEnableShader(bloomDown_.id);
    int slotA = POST_TEX_A;
    rlSetUniform(locBloomDownSrc_, &slotA, RL_SHADER_UNIFORM_INT, 1);
    unsigned int srcTex = hdrFrame_.texture;
    int srcW = hdrFrame_.width, srcH = hdrFrame_.height;
    for (int i = 0; i < BLOOM_LEVELS; ++i) {
        bindFbo(bloom_[i].fbo, bloom_[i].width, bloom_[i].height);
        const float texel[2] = {1.0f / static_cast<float>(srcW), 1.0f / static_cast<float>(srcH)};
        rlSetUniform(locBloomDownTexel_, texel, RL_SHADER_UNIFORM_VEC2, 1);
        const float first = (i == 0) ? 1.0f : 0.0f;
        rlSetUniform(locBloomDownFirst_, &first, RL_SHADER_UNIFORM_FLOAT, 1);
        rlActiveTextureSlot(POST_TEX_A);
        rlEnableTexture(srcTex);
        drawFullscreenTriangle(fullscreenVao_);
        srcTex = bloom_[i].texture;
        srcW = bloom_[i].width;
        srcH = bloom_[i].height;
    }

    // Upsample (additive): bloom_[BLOOM_LEVELS-1] -> ... -> bloom_[0]
    blendAdditiveNoDepth();
    rlEnableShader(bloomUp_.id);
    rlSetUniform(locBloomUpSrc_, &slotA, RL_SHADER_UNIFORM_INT, 1);
    for (int i = BLOOM_LEVELS - 1; i > 0; --i) {
        bindFbo(bloom_[i - 1].fbo, bloom_[i - 1].width, bloom_[i - 1].height);
        const float texel[2] = {1.0f / static_cast<float>(bloom_[i].width), 1.0f / static_cast<float>(bloom_[i].height)};
        rlSetUniform(locBloomUpTexel_, texel, RL_SHADER_UNIFORM_VEC2, 1);
        rlActiveTextureSlot(POST_TEX_A);
        rlEnableTexture(bloom_[i].texture);
        drawFullscreenTriangle(fullscreenVao_);
    }

    rlActiveTextureSlot(POST_TEX_A);
    rlDisableTexture();
    rlDisableShader();
}

void Renderer::runPostProcessing(bool thermal) {
    bindFbo(finalTarget_.id, settings_.width, settings_.height);
    blendOffNoDepth();
    rlEnableShader(post_.id);

    int slotA = POST_TEX_A;
    int slotB = POST_TEX_B;
    rlActiveTextureSlot(POST_TEX_A);
    rlEnableTexture(hdrFrame_.texture);
    rlSetUniform(locPostHdr_, &slotA, RL_SHADER_UNIFORM_INT, 1);

    rlActiveTextureSlot(POST_TEX_B);
    rlEnableTexture(bloom_[0].texture);
    rlSetUniform(locPostBloom_, &slotB, RL_SHADER_UNIFORM_INT, 1);

    const float bloomStrength = (settings_.postEffects && !thermal) ? 0.22f : 0.0f;
    const float tm = thermal ? 0.0f : 1.0f;
    const float brightness = std::clamp(settings_.brightness, 0.5f, 1.5f);
    rlSetUniform(locPostBloomStrength_, &bloomStrength, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locPostToneMapping_, &tm, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locPostBrightness_, &brightness, RL_SHADER_UNIFORM_FLOAT, 1);

    drawFullscreenTriangle(fullscreenVao_);

    rlActiveTextureSlot(POST_TEX_B);
    rlDisableTexture();
    rlActiveTextureSlot(POST_TEX_A);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlDisableShader();
    blendAlphaNoDepth();
    rlDisableFramebuffer();
}

void Renderer::drawSoft(const std::vector<SoftParticle>& soft, const CameraData& camera,
                        const Matrix& viewProj, bool thermal) {
    const int count = static_cast<int>(soft.size());
    lastSoft_ = count;
    if (count == 0) return;
    rlDrawRenderBatchActive();

    softOrder_.clear();
    softOrder_.reserve(soft.size());
    for (int i = 0; i < count; ++i) {
        const float* m = soft[static_cast<std::size_t>(i)].transform;
        const Vec3 d{m[12] - camera.eye.x, m[13] - camera.eye.y, m[14] - camera.eye.z};
        softOrder_.push_back({-dot(d, d), i});
    }
    std::sort(softOrder_.begin(), softOrder_.end());
    softSorted_.resize(soft.size());
    for (int i = 0; i < count; ++i) {
        softSorted_[static_cast<std::size_t>(i)] =
            soft[static_cast<std::size_t>(softOrder_[static_cast<std::size_t>(i)].second)];
    }

    if (softBuffer_ == 0) {
        softCapacity_ = std::max(count + count / 2 + 64, 64);
        softBuffer_ = rlLoadVertexBuffer(nullptr, softCapacity_ * static_cast<int>(sizeof(SoftParticle)), true);
        rlEnableVertexArray(softCube_.vaoId);
        rlEnableVertexBuffer(softBuffer_);
        const int stride = static_cast<int>(sizeof(SoftParticle));
        for (unsigned int col = 0; col < 4; ++col) {
            rlEnableVertexAttribute(LOC_TRANSFORM + col);
            rlSetVertexAttribute(LOC_TRANSFORM + col, 4, RL_FLOAT, false, stride, static_cast<int>(col * 4 * sizeof(float)));
            rlSetVertexAttributeDivisor(LOC_TRANSFORM + col, 1);
        }
        rlEnableVertexAttribute(LOC_COLOR);
        rlSetVertexAttribute(LOC_COLOR, 4, RL_FLOAT, false, stride, static_cast<int>(16 * sizeof(float)));
        rlSetVertexAttributeDivisor(LOC_COLOR, 1);
        rlEnableVertexAttribute(LOC_EXTRA);
        rlSetVertexAttribute(LOC_EXTRA, 4, RL_FLOAT, false, stride, static_cast<int>(20 * sizeof(float)));
        rlSetVertexAttributeDivisor(LOC_EXTRA, 1);
        rlEnableVertexAttribute(LOC_EXTRA2);
        rlSetVertexAttribute(LOC_EXTRA2, 4, RL_FLOAT, false, stride, static_cast<int>(24 * sizeof(float)));
        rlSetVertexAttributeDivisor(LOC_EXTRA2, 1);
        rlDisableVertexBuffer();
        rlDisableVertexArray();
    } else if (count > softCapacity_) {
        softCapacity_ = count + count / 2 + 64;
    }
    uploadBufferOrphaned(softBuffer_, softCapacity_ * static_cast<int>(sizeof(SoftParticle)),
                         softSorted_.data(), count * static_cast<int>(sizeof(SoftParticle)));

    rlEnableShader(soft_.id);
    rlSetUniformMatrix(locSViewProj_, viewProj);
    rlSetUniformMatrix(locSInv_, MatrixInvert(viewProj));
    const Vector3 eye = toRaylib(camera.eye);
    rlSetUniform(locSEye_, &eye, RL_SHADER_UNIFORM_VEC3, 1);
    const float th = thermal ? 1.0f : 0.0f;
    rlSetUniform(locSThermal_, &th, RL_SHADER_UNIFORM_FLOAT, 1);
    rlActiveTextureSlot(DEPTH_TEX_SLOT);
    rlEnableTexture(depthCopy_.texture);
    int slot = DEPTH_TEX_SLOT;
    rlSetUniform(locSDepth_, &slot, RL_SHADER_UNIFORM_INT, 1);

    enableSoftBlend();
    rlSetCullFace(RL_CULL_FACE_FRONT);
    rlEnableVertexArray(softCube_.vaoId);
    rlDrawVertexArrayElementsInstanced(0, softCube_.triangleCount * 3, nullptr, count);
    rlDisableVertexArray();
    rlSetCullFace(RL_CULL_FACE_BACK);
    disableSoftBlend();

    rlActiveTextureSlot(DEPTH_TEX_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(SHADOW_TEX_SLOT);
    rlDisableShader();
}

void Renderer::drawCones(const FrameEffects& effects, const CameraData& camera, const Matrix& viewProj) {
    const int count = std::clamp(effects.lightConeCount, 0, MAX_LIGHT_CONES);
    if (count <= 0 || !cone_.id || !coneMesh_.vaoId) return;
    rlDrawRenderBatchActive();

    if (coneBuffer_ == 0) {
        coneCapacity_ = std::max(count, MAX_LIGHT_CONES);
        coneBuffer_ = rlLoadVertexBuffer(nullptr, coneCapacity_ * static_cast<int>(sizeof(LightCone)), true);
        rlEnableVertexArray(coneMesh_.vaoId);
        rlEnableVertexBuffer(coneBuffer_);
        const int stride = static_cast<int>(sizeof(LightCone));
        for (unsigned int col = 0; col < 4; ++col) {
            rlEnableVertexAttribute(LOC_TRANSFORM + col);
            rlSetVertexAttribute(LOC_TRANSFORM + col, 4, RL_FLOAT, false, stride, static_cast<int>(col * 4 * sizeof(float)));
            rlSetVertexAttributeDivisor(LOC_TRANSFORM + col, 1);
        }
        rlEnableVertexAttribute(LOC_COLOR);
        rlSetVertexAttribute(LOC_COLOR, 4, RL_FLOAT, false, stride, static_cast<int>(16 * sizeof(float)));
        rlSetVertexAttributeDivisor(LOC_COLOR, 1);
        rlDisableVertexBuffer();
        rlDisableVertexArray();
    } else if (count > coneCapacity_) {
        coneCapacity_ = count;
    }
    uploadBufferOrphaned(coneBuffer_, coneCapacity_ * static_cast<int>(sizeof(LightCone)),
                         effects.lightCones, count * static_cast<int>(sizeof(LightCone)));

    rlEnableShader(cone_.id);
    rlSetUniformMatrix(locCViewProj_, viewProj);
    rlSetUniformMatrix(locCInv_, MatrixInvert(viewProj));
    const Vector3 eye = toRaylib(camera.eye);
    rlSetUniform(locCEye_, &eye, RL_SHADER_UNIFORM_VEC3, 1);
    rlActiveTextureSlot(DEPTH_TEX_SLOT);
    rlEnableTexture(depthCopy_.texture);
    int slot = DEPTH_TEX_SLOT;
    rlSetUniform(locCDepth_, &slot, RL_SHADER_UNIFORM_INT, 1);

    // Additive (GL_ONE, GL_ONE), depth test ON, depth write OFF, two-sided.
    blendAdditiveNoDepth();
    rlEnableDepthTest();
    rlDisableBackfaceCulling();
    rlEnableVertexArray(coneMesh_.vaoId);
    rlDrawVertexArrayElementsInstanced(0, coneMesh_.triangleCount * 3, nullptr, count);
    rlDisableVertexArray();
    rlEnableBackfaceCulling();
    blendAlphaWithDepth();

    rlActiveTextureSlot(DEPTH_TEX_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(SHADOW_TEX_SLOT);
    rlDisableShader();
}

void Renderer::drawSky(const Matrix& viewProj, const Mood& m) {
    blendOffNoDepth();
    rlEnableShader(sky_.id);
    rlSetUniformMatrix(locSkyInvVP_, MatrixInvert(viewProj));
    const Vector3 light = Vector3Normalize(toRaylib(m.lightDir));
    rlSetUniform(locSkyLight_, &light, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locSkyHorizon_, m.fogColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locSkyZenith_, m.zenithColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locSkySun_, m.sunColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locSkyCloud_, m.cloudColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locSkyCloudShadow_, m.cloudShadow, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locSkyCover_, &m.cloudCover, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locSkySunStrength_, &m.sunStrength, RL_SHADER_UNIFORM_FLOAT, 1);
    drawFullscreenTriangle(fullscreenVao_);
    rlDisableShader();
    blendAlphaWithDepth();
}

void Renderer::beginFrame(const CameraData& camera, const std::vector<Instance>& instances, Vec3 shadowCenter,
                          float shadowRadius, const std::vector<Instance>* nearView, float nearFovDeg,
                          const FrameEffects* effects, const std::vector<SoftParticle>* soft,
                          const Mood* mood) {
    rlDrawRenderBatchActive();
    lastSoft_ = 0;
    lastLights_ = 0;
    const Mood m = mood ? *mood : moodDefault();
    const Vector3 lightVec = Vector3Normalize(toRaylib(m.lightDir));
    const int shadowless = effects ? effects->shadowlessCount : 0;
    uploadInstances(instances, shadowless);
    const int worldCount = static_cast<int>(instances.size());

    const CameraAxes axes = cameraAxes(camera);
    const bool withFar = settings_.distantShadows && shadowRadius > 5.0f;
    const float nearRadius = withFar ? std::min(shadowRadius, 24.0f) : shadowRadius;
    Vec3 nearCenter = shadowCenter;
    if (withFar) {
        Vec3 forwardXZ{axes.forward.x, 0.0f, axes.forward.z};
        const float l = length(forwardXZ);
        if (l > 0.01f) forwardXZ = forwardXZ * (1.0f / l);
        nearCenter = {camera.eye.x + forwardXZ.x * (nearRadius * 0.45f), 0.0f,
                      camera.eye.z + forwardXZ.z * (nearRadius * 0.45f)};
    }
    const Matrix lightVPNear = computeLightVP(nearCenter, nearRadius, shadowSize_[0], m.lightDir);
    const float farRadius = std::max(shadowRadius * 2.8f, 95.0f);
    const Matrix lightVPFar = withFar ? computeLightVP(shadowCenter, farRadius, shadowSize_[1], m.lightDir) : lightVPNear;

    // --- Pass 1: Shadow maps (Near + optional Far) --------------------------
    auto drawShadowMap = [&](int k, const Matrix& vp) {
        rlEnableFramebuffer(shadowFbo_[k]);
        rlViewport(0, 0, shadowSize_[k], shadowSize_[k]);
        rlEnableDepthTest();
        rlEnableDepthMask();
        rlClearScreenBuffers();
        rlEnableShader(depth_.id);
        rlSetUniformMatrix(locDepthLightVP_, vp);
        enableShadowBias();
        drawInstances(true);
        disableShadowBias();
        rlDisableShader();
        rlDisableFramebuffer();
    };
    drawShadowMap(0, lightVPNear);
    if (withFar) drawShadowMap(1, lightVPFar);

    // --- Pass 2: World into the MSAA HDR render target -----------------------
    const bool thermal = effects && effects->thermal;
    RenderTexture2D target{};
    target.id = msaa_.fbo;
    target.texture.width = width3d_;
    target.texture.height = height3d_;
    BeginTextureMode(target);
    if (thermal) clearColorAndDepthLinear(0.035f, 0.035f, 0.035f);
    else clearColorAndDepthLinear(m.fogColor[0], m.fogColor[1], m.fogColor[2]);

    Camera3D cam{};
    cam.position = toRaylib(camera.eye);
    cam.target = Vector3Add(cam.position, toRaylib(axes.forward));
    cam.up = toRaylib(axes.up);
    cam.fovy = camera.fovDeg;
    cam.projection = CAMERA_PERSPECTIVE;

    rlSetClipPlanes(0.08, 600.0);
    BeginMode3D(cam);
    const Matrix viewProj = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());

    // Procedural sky (gradient, sun, clouds) behind the world.
    if (m.skyShader && !thermal && shadowRadius > 5.0f) {
        drawSky(viewProj, m);
    }

    rlEnableShader(scene_.id);
    rlSetUniform(locLightDir_, &lightVec, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locLightColor_, m.lightColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locSky_, m.skyColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locGround_, m.groundColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locFogColor_, m.fogColor, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locFogDensity_, &m.fogDensity, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniformMatrix(locViewProj_, viewProj);
    rlSetUniformMatrix(locLightVP_, lightVPNear);
    rlSetUniformMatrix(locLightVPFar_, lightVPFar);
    const float farOn = withFar ? 1.0f : 0.0f;
    if (locDistantShadowsOn_ >= 0) rlSetUniform(locDistantShadowsOn_, &farOn, RL_SHADER_UNIFORM_FLOAT, 1);
    const float worldTexelNear = 2.0f * nearRadius / static_cast<float>(std::max(shadowSize_[0], 1));
    const float worldTexelFar = 2.0f * farRadius / static_cast<float>(std::max(shadowSize_[1], 1));
    if (locShadowWorldTexel_ >= 0) rlSetUniform(locShadowWorldTexel_, &worldTexelNear, RL_SHADER_UNIFORM_FLOAT, 1);
    if (locShadowWorldTexelFar_ >= 0) rlSetUniform(locShadowWorldTexelFar_, &worldTexelFar, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locEye_, &cam.position, RL_SHADER_UNIFORM_VEC3, 1);

    rlActiveTextureSlot(SHADOW_TEX_SLOT);
    rlEnableTexture(shadowDepth_[0]);
    int slotNear = SHADOW_TEX_SLOT;
    rlSetUniform(locShadowMap_, &slotNear, RL_SHADER_UNIFORM_INT, 1);

    rlActiveTextureSlot(SHADOW_FAR_SLOT);
    rlEnableTexture(shadowDepth_[1]);
    int slotFar = SHADOW_FAR_SLOT;
    if (locShadowMapFar_ >= 0) rlSetUniform(locShadowMapFar_, &slotFar, RL_SHADER_UNIFORM_INT, 1);

    const float thFloat = thermal ? 1.0f : 0.0f;
    float flashlightStrength = (effects && effects->flashlight) ? effects->flashlightStrength : 0.0f;
    const Vector3 flashlightPos = effects ? toRaylib(effects->flashlightPos) : Vector3{};
    const Vector3 flashlightDir = effects ? toRaylib(effects->flashlightDir) : Vector3{0.0f, 0.0f, 1.0f};
    rlSetUniform(locThermal_, &thFloat, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(locFlashlightPos_, &flashlightPos, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locFlashlightDir_, &flashlightDir, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(locFlashlightStrength_, &flashlightStrength, RL_SHADER_UNIFORM_FLOAT, 1);
    uploadPointLights(effects, (settings_.postEffects || shadowRadius <= 5.0f || (effects && effects->forceLights)) && !thermal);
    uploadEnemyLights(effects, !thermal);
    auto setWeaponPattern = [&](bool on, const Mat4& inv) {
        const float flag = on ? 1.0f : 0.0f;
        if (locWeaponPatternOn_ >= 0) rlSetUniform(locWeaponPatternOn_, &flag, RL_SHADER_UNIFORM_FLOAT, 1);
        if (on && locWeaponInv_ >= 0) {
            // Mat4 is column-major (m[col*4+row]), raylib's Matrix is row-major (m0,m4,m8,m12 = first row).
            const Matrix mtx{inv.m[0], inv.m[4], inv.m[8],  inv.m[12],
                             inv.m[1], inv.m[5], inv.m[9],  inv.m[13],
                             inv.m[2], inv.m[6], inv.m[10], inv.m[14],
                             inv.m[3], inv.m[7], inv.m[11], inv.m[15]};
            rlSetUniformMatrix(locWeaponInv_, mtx);
        }
    };
    auto setSkinUniforms = [&]() {
        const float sTime = effects ? effects->skinTime : 0.0f;
        const float sHeat = effects ? std::clamp(effects->skinHeat, 0.0f, 1.0f) : 0.0f;
        const float sTier = effects ? std::clamp(effects->skinTier, 0.0f, 1.0f) : 0.0f;
        const float sAim = effects ? std::clamp(effects->skinAim, 0.0f, 1.0f) : 0.0f;
        if (locSkinTime_ >= 0) rlSetUniform(locSkinTime_, &sTime, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinHeat_ >= 0) rlSetUniform(locSkinHeat_, &sHeat, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinTier_ >= 0) rlSetUniform(locSkinTier_, &sTier, RL_SHADER_UNIFORM_FLOAT, 1);
        if (locSkinAim_ >= 0) rlSetUniform(locSkinAim_, &sAim, RL_SHADER_UNIFORM_FLOAT, 1);
    };
    setWeaponPattern(effects && effects->weaponPatternWorld, effects ? effects->weaponInvWorld : Mat4{});
    setSkinUniforms();

    drawInstances(false);
    rlDisableShader();

    // --- Copy depth for SSAO, light cones, and soft particles ----------------
    const bool needsSsao = settings_.ssao && !thermal && shadowRadius > 5.0f;
    const bool needsSoft = soft && !soft->empty();
    const bool needsCones = effects && effects->lightConeCount > 0 && !thermal;
    if (needsSsao || needsSoft || needsCones) {
        softOk_ = copyDepth(msaa_.fbo, depthCopy_);
    } else {
        softOk_ = true;
    }

    // --- Pass 2a: SSAO onto the world (before cones, smoke & weapon) ---------
    if (needsSsao && softOk_) {
        computeAndApplySsao(camera, viewProj);
    }

    // --- Pass 2b: Volumetric flashlight cones in blackout (before smoke) -----
    if (needsCones && softOk_) {
        drawCones(*effects, camera, viewProj);
    }

    // --- Pass 2c: Soft particles (smoke, fire, scorch marks) -----------------
    if (needsSoft && softOk_) {
        SetShaderValue(soft_, locSLight_, &lightVec, SHADER_UNIFORM_VEC3);
        SetShaderValue(soft_, locSLightColor_, m.lightColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(soft_, locSSky_, m.skyColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(soft_, locSGround_, m.groundColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(soft_, locSFog_, m.fogColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(soft_, locSFogDensity_, &m.fogDensity, SHADER_UNIFORM_FLOAT);
        drawSoft(*soft, camera, viewProj, thermal);
    }

    EndMode3D();

    // --- Pass 3: Viewmodel weapon in hand ------------------------------------
    if (nearView && !nearView->empty()) {
        rlDrawRenderBatchActive();
        clearDepthOnly();
        uploadInstances(*nearView, 0);
        cam.fovy = nearFovDeg;
        rlSetClipPlanes(0.02, 20.0);
        BeginMode3D(cam);
        const Matrix nearProj = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
        rlEnableShader(scene_.id);
        rlSetUniformMatrix(locViewProj_, nearProj);
        flashlightStrength = 0.0f;
        rlSetUniform(locFlashlightStrength_, &flashlightStrength, RL_SHADER_UNIFORM_FLOAT, 1);
        setWeaponPattern(effects && effects->weaponPatternView, effects ? effects->weaponInvView : Mat4{});
        setSkinUniforms();
        rlSetCullFace(RL_CULL_FACE_FRONT);
        drawInstances(false);
        rlSetCullFace(RL_CULL_FACE_BACK);
        rlDisableShader();
        EndMode3D();
        rlSetClipPlanes(0.08, 600.0);
        lastInstances_ = worldCount + static_cast<int>(nearView->size());
    }

    rlActiveTextureSlot(SHADOW_FAR_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(SHADOW_TEX_SLOT);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    EndTextureMode();

    // --- Pass 4: HDR resolve, bloom & tone mapping ---------------------------
    resolveMsaa(msaa_.fbo, hdrFrame_.fbo, width3d_, height3d_);
    if (settings_.postEffects && !thermal) computeBloom();
    runPostProcessing(thermal);

    // --- Pass 5: 2D HUD at full resolution onto finalTarget_ -----------------
    BeginTextureMode(finalTarget_);
    rlDisableDepthTest();
}

void Renderer::endFrame() {
    EndTextureMode();
}

void Renderer::present() {
    rlDrawRenderBatchActive();
    blitToWindow(finalTarget_.id, settings_.width, settings_.height, GetRenderWidth(), GetRenderHeight());
}

Image Renderer::readFrame() const {
    Image img = LoadImageFromTexture(finalTarget_.texture);
    ImageFlipVertical(&img);
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    return img;
}

} // namespace milly
