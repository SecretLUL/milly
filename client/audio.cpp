#include "client/audio.h"
#include "client/audio_synth.h"

// miniaudio is a single-header library. It is compiled right here,
// together with stb_vorbis for OGG files and ma_reverb_node/verblib for reverb.
#define STB_VORBIS_HEADER_ONLY
#include <extras/stb_vorbis.c>

#define MA_NO_ENCODING
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#undef STB_VORBIS_HEADER_ONLY
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <extras/stb_vorbis.c>
#include <extras/nodes/ma_reverb_node/ma_reverb_node.c>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr int RATE = AUDIO_SAMPLE_RATE;
constexpr ma_uint32 CHANNELS = 2;
constexpr float DISTANT_RANGE = 28.0f; // beyond this distance 3D sounds become muffled and get more reverb

// Atomic helper for maximum of positive floats (lock-free, ASan-safe).
void atomicMax(std::atomic<float>& target, float value) {
    float old = target.load(std::memory_order_relaxed);
    while (value > old && !target.compare_exchange_weak(old, value, std::memory_order_relaxed)) {}
}

// --- Custom node 1: Group volume + RMS loudness meter ---
struct MeterNode {
    ma_node_base base{};
    ma_uint32 channels = CHANNELS;
    std::atomic<float> targetVolume{1.0f};
    std::atomic<float> duckFactor{1.0f};
    float currentVolume = 1.0f;
    // Fixed scale (1e6) for lock-free energy sum of active samples (> -60 dBFS).
    std::atomic<std::uint64_t> energySum{0};
    std::atomic<std::uint64_t> activeSamples{0};
    std::atomic<float> peak{0.0f};
    bool ready = false;

    void reset() {
        energySum.store(0, std::memory_order_relaxed);
        activeSamples.store(0, std::memory_order_relaxed);
        peak.store(0.0f, std::memory_order_relaxed);
    }

    float rmsDb() const {
        const std::uint64_t n = activeSamples.load(std::memory_order_relaxed);
        if (n == 0) return -100.0f;
        const double mean = static_cast<double>(energySum.load(std::memory_order_relaxed)) / (1.0e6 * static_cast<double>(n));
        if (mean <= 1.0e-12) return -100.0f;
        return static_cast<float>(10.0 * std::log10(mean));
    }
};

void meterProcess(ma_node* pNode, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut,
                  ma_uint32* pFrameCountOut) {
    (void)pFrameCountIn;
    auto* m = reinterpret_cast<MeterNode*>(pNode);
    const ma_uint32 frames = *pFrameCountOut;
    const ma_uint32 ch = m->channels;
    const float* in = (ppFramesIn && ppFramesIn[0]) ? ppFramesIn[0] : nullptr;
    float* out = ppFramesOut[0];
    if (!in) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * ch * sizeof(float));
        return;
    }

    const float target = m->targetVolume.load(std::memory_order_relaxed) * m->duckFactor.load(std::memory_order_relaxed);
    float gain = m->currentVolume;
    constexpr float SMOOTHING = 0.004f; // smooth tracking (~5 ms, no clicks)
    float blockPeak = 0.0f;
    std::uint64_t blockEnergy = 0;
    std::uint64_t blockActive = 0;

    for (ma_uint32 i = 0; i < frames; ++i) {
        gain += (target - gain) * SMOOTHING;
        for (ma_uint32 c = 0; c < ch; ++c) {
            const float x = in[i * ch + c] * gain;
            out[i * ch + c] = x;
            const float ax = std::fabs(x);
            if (ax > blockPeak) blockPeak = ax;
            if (ax > 0.001f) { // > -60 dBFS
                const float clamped = ax > 4.0f ? 4.0f : ax;
                blockEnergy += static_cast<std::uint64_t>(clamped * clamped * 1.0e6f);
                ++blockActive;
            }
        }
    }
    m->currentVolume = gain;
    if (blockPeak > 0.0f) atomicMax(m->peak, blockPeak);
    if (blockActive > 0) {
        m->energySum.fetch_add(blockEnergy, std::memory_order_relaxed);
        m->activeSamples.fetch_add(blockActive, std::memory_order_relaxed);
    }
}

ma_node_vtable METER_VTABLE = {
    meterProcess,
    nullptr,
    1,
    1,
    0,
};

bool initMeter(ma_node_graph* graph, MeterNode& m) {
    ma_node_config cfg = ma_node_config_init();
    cfg.vtable = &METER_VTABLE;
    cfg.pInputChannels = &m.channels;
    cfg.pOutputChannels = &m.channels;
    if (ma_node_init(graph, &cfg, nullptr, &m.base) != MA_SUCCESS) return false;
    m.ready = true;
    return true;
}

// --- Custom node 2: Master limiter + peak level meter ---
// Prevents clipping even with 24 firing enemies + multiple simultaneous explosions.
struct LimiterNode {
    ma_node_base base{};
    ma_uint32 channels = CHANNELS;
    float gain = 1.0f;
    std::atomic<float> peakPre{0.0f};
    std::atomic<float> peakPost{0.0f};
    std::atomic<float> currentLevel{0.0f};
    std::atomic<int> engagements{0};
    bool ready = false;

    void reset() {
        peakPre.store(0.0f, std::memory_order_relaxed);
        peakPost.store(0.0f, std::memory_order_relaxed);
        currentLevel.store(0.0f, std::memory_order_relaxed);
        engagements.store(0, std::memory_order_relaxed);
    }
};

void limiterProcess(ma_node* pNode, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut,
                    ma_uint32* pFrameCountOut) {
    (void)pFrameCountIn;
    auto* b = reinterpret_cast<LimiterNode*>(pNode);
    const ma_uint32 frames = *pFrameCountOut;
    const ma_uint32 ch = b->channels;
    const float* in = (ppFramesIn && ppFramesIn[0]) ? ppFramesIn[0] : nullptr;
    float* out = ppFramesOut[0];
    if (!in) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * ch * sizeof(float));
        return;
    }

    constexpr float THRESHOLD = 0.80f; // soft limiter engages at -1.9 dBFS
    constexpr float CEILING = 0.96f;   // maximum peak: -0.35 dBFS (guaranteed no clipping)
    constexpr float ATTACK = 0.08f;    // very fast attack (~0.25 ms)
    constexpr float RELEASE = 0.0004f; // smooth release (~52 ms)

    float gain = b->gain;
    float preMax = 0.0f;
    float postMax = 0.0f;
    int localEngagements = 0;

    for (ma_uint32 i = 0; i < frames; ++i) {
        float level = 0.0f;
        for (ma_uint32 c = 0; c < ch; ++c) {
            const float ax = std::fabs(in[i * ch + c]);
            if (ax > level) level = ax;
        }
        if (level > preMax) preMax = level;

        float targetGain = 1.0f;
        if (level > THRESHOLD) {
            const float limited = THRESHOLD + (CEILING - THRESHOLD) * std::tanh((level - THRESHOLD) / 0.35f);
            targetGain = limited / level;
            if (localEngagements == 0) localEngagements = 1;
        }
        const float rate = targetGain < gain ? ATTACK : RELEASE;
        gain += (targetGain - gain) * rate;

        for (ma_uint32 c = 0; c < ch; ++c) {
            float y = in[i * ch + c] * gain;
            // Final safety stage (soft-clip + hard ceiling +-0.97)
            if (y > CEILING) y = CEILING + 0.005f * std::tanh((y - CEILING) * 8.0f);
            else if (y < -CEILING) y = -CEILING - 0.005f * std::tanh((-y - CEILING) * 8.0f);
            y = std::clamp(y, -0.97f, 0.97f);
            out[i * ch + c] = y;
            const float ay = std::fabs(y);
            if (ay > postMax) postMax = ay;
        }
    }
    b->gain = gain;
    if (preMax > 0.0f) atomicMax(b->peakPre, preMax);
    if (postMax > 0.0f) {
        atomicMax(b->peakPost, postMax);
        atomicMax(b->currentLevel, postMax);
    }
    if (localEngagements > 0) b->engagements.fetch_add(localEngagements, std::memory_order_relaxed);
}

ma_node_vtable LIMITER_VTABLE = {
    limiterProcess,
    nullptr,
    1,
    1,
    0,
};

bool initLimiter(ma_node_graph* graph, LimiterNode& b) {
    ma_node_config cfg = ma_node_config_init();
    cfg.vtable = &LIMITER_VTABLE;
    cfg.pInputChannels = &b.channels;
    cfg.pOutputChannels = &b.channels;
    if (ma_node_init(graph, &cfg, nullptr, &b.base) != MA_SUCCESS) return false;
    b.ready = true;
    return true;
}

// What is loaded per sound and how it plays.
struct SoundPlan {
    const char* file;  // filename prefix in soundDir, nullptr = procedurally generated
    int variants;      // file_1 ... file_N (0 = single file without number)
    const char* ext;
    int voices;        // max overlapping voices per variant
    float volume;
    float minRange;    // full volume distance (meters), for 3D sounds
    SoundGroup group;
    bool spatialMuffle; // needs extra muffled voices for behind-wall / distant playback
};

const SoundPlan PLANS[] = {
    /* TestTone             */ {nullptr, 0, "", 4, 1.0f, 4.0f, SoundGroup::Menu, false},
    /* Shot                 */ {"shot", 4, ".wav", 4, 0.56f, 6.0f, SoundGroup::Sfx, false},
    /* EnemyShot            */ {"enemy_shot", 3, ".wav", 5, 0.88f, 14.0f, SoundGroup::Sfx, true},
    /* Reload               */ {"reload", 0, ".wav", 2, 0.55f, 4.0f, SoundGroup::Sfx, false},
    /* DryFire              */ {nullptr, 0, "", 4, 0.50f, 4.0f, SoundGroup::Sfx, false},
    /* Footstep             */ {"step", 5, ".ogg", 2, 0.48f, 4.0f, SoundGroup::Sfx, true},
    /* Land                 */ {"landing", 3, ".ogg", 2, 0.65f, 4.0f, SoundGroup::Sfx, false},
    /* Impact               */ {"impact", 5, ".ogg", 2, 0.62f, 6.0f, SoundGroup::Sfx, true},
    /* HitBody              */ {"hit_body", 5, ".ogg", 2, 0.72f, 6.0f, SoundGroup::Sfx, true},
    /* Hitmarker            */ {"hitmarker", 3, ".wav", 4, 0.90f, 4.0f, SoundGroup::Hits, false},
    /* Headshot             */ {"headshot", 2, ".wav", 3, 0.78f, 4.0f, SoundGroup::Hits, false},
    /* Kill                 */ {"kill", 2, ".wav", 3, 0.98f, 4.0f, SoundGroup::Hits, false},
    /* Damage               */ {"damage", 3, ".ogg", 2, 0.78f, 4.0f, SoundGroup::Sfx, false},
    /* Death                */ {nullptr, 0, "", 1, 0.60f, 4.0f, SoundGroup::Menu, false},
    /* ShotSuppressed       */ {nullptr, 0, "", 4, 0.68f, 6.0f, SoundGroup::Sfx, false},
    /* ShotgunBlast         */ {"buckshot", 2, ".wav", 3, 0.74f, 6.0f, SoundGroup::Sfx, true},
    /* GrenadeLaunch        */ {nullptr, 0, "", 2, 0.78f, 4.0f, SoundGroup::Sfx, false},
    /* Explosion            */ {"explosion", 2, ".wav", 4, 0.92f, 20.0f, SoundGroup::Sfx, true},
    /* ToggleMode           */ {nullptr, 0, "", 3, 0.42f, 4.0f, SoundGroup::Sfx, false},
    /* KnifeHit             */ {"knife_hit", 2, ".ogg", 2, 0.85f, 4.0f, SoundGroup::Sfx, false},
    /* Throw                */ {nullptr, 0, "", 3, 0.48f, 4.0f, SoundGroup::Sfx, true},
    /* GrenadePin           */ {"grenade_pin", 0, ".ogg", 2, 0.75f, 4.0f, SoundGroup::Sfx, false},
    /* GrenadeBounce        */ {"grenade_bounce", 3, ".wav", 3, 0.58f, 6.0f, SoundGroup::Sfx, true},
    /* FlashBang            */ {"flash_bang", 0, ".ogg", 2, 0.92f, 20.0f, SoundGroup::Sfx, true},
    /* EarRing              */ {nullptr, 0, "", 1, 0.35f, 4.0f, SoundGroup::Menu, false},
    /* SmokeHiss            */ {nullptr, 0, "", 3, 0.48f, 6.0f, SoundGroup::Sfx, true},
    /* PlateInsert          */ {"plate_velcro", 0, ".wav", 2, 0.68f, 4.0f, SoundGroup::Sfx, false},
    /* PlateBreak           */ {"plate_break", 2, ".ogg", 2, 0.88f, 4.0f, SoundGroup::Sfx, false},
    /* HelmetHit            */ {"helmet_hit", 2, ".wav", 3, 0.68f, 8.0f, SoundGroup::Sfx, true},
    /* MetalStep            */ {"metal_ring", 3, ".ogg", 3, 0.35f, 4.0f, SoundGroup::Sfx, true},
    /* Revive               */ {"revive", 0, ".ogg", 2, 0.75f, 4.0f, SoundGroup::Sfx, false},
    /* WaveStart            */ {nullptr, 0, "", 1, 0.52f, 4.0f, SoundGroup::Menu, false},
    /* WaveEnd              */ {nullptr, 0, "", 1, 0.52f, 4.0f, SoundGroup::Menu, false},
    /* Detected             */ {nullptr, 0, "", 2, 0.38f, 4.0f, SoundGroup::Menu, false},
    /* ShotSmg              */ {"shot_smg", 3, ".wav", 5, 0.52f, 6.0f, SoundGroup::Sfx, false},
    /* ShotShotgun          */ {"shot_buckshot", 2, ".wav", 3, 0.76f, 6.0f, SoundGroup::Sfx, false},
    /* ShotPistol           */ {"shot_pistol", 3, ".wav", 4, 0.60f, 6.0f, SoundGroup::Sfx, false},
    /* ShotSmgSuppressed    */ {nullptr, 0, "", 5, 0.64f, 6.0f, SoundGroup::Sfx, false},
    /* ShotShotgunSuppressed*/ {nullptr, 0, "", 3, 0.78f, 6.0f, SoundGroup::Sfx, false},
    /* ShotPistolSuppressed */ {nullptr, 0, "", 4, 0.56f, 6.0f, SoundGroup::Sfx, false},
    /* PumpBack             */ {"pump_back", 0, ".ogg", 2, 0.76f, 4.0f, SoundGroup::Sfx, false},
    /* PumpForward          */ {"pump_forward", 0, ".ogg", 2, 0.76f, 4.0f, SoundGroup::Sfx, false},
    /* ShellInsert          */ {"round", 0, ".ogg", 3, 0.58f, 4.0f, SoundGroup::Sfx, false},
    /* WeaponDraw           */ {"weapon_draw", 0, ".ogg", 2, 0.58f, 4.0f, SoundGroup::Sfx, false},
    /* ReloadPistol         */ {"reload_pistol", 0, ".wav", 2, 0.54f, 4.0f, SoundGroup::Sfx, false},
    /* ShotSniper           */ {"shot_sniper", 2, ".wav", 3, 0.85f, 8.0f, SoundGroup::Sfx, false},
    /* ShotSniperSuppressed */ {nullptr, 0, "", 3, 0.82f, 8.0f, SoundGroup::Sfx, false},
    /* ShotLmg              */ {nullptr, 0, "", 5, 0.64f, 8.0f, SoundGroup::Sfx, false},
    /* ShotLmgSuppressed    */ {nullptr, 0, "", 5, 0.72f, 6.0f, SoundGroup::Sfx, false},
    /* ShotGrenadeLauncher  */ {nullptr, 0, "", 3, 0.90f, 10.0f, SoundGroup::Sfx, false},
    /* ShotDmr              */ {nullptr, 0, "", 4, 0.68f, 8.0f, SoundGroup::Sfx, false},
    /* ShotDmrSuppressed    */ {nullptr, 0, "", 4, 0.72f, 10.0f, SoundGroup::Sfx, true},
    /* ShotVal              */ {nullptr, 0, "", 5, 0.62f, 5.0f, SoundGroup::Sfx, false},
    /* ShotDeagle           */ {"shot_deagle", 3, ".wav", 4, 0.84f, 8.0f, SoundGroup::Sfx, false},
    /* ShotDeagleSuppressed */ {nullptr, 0, "", 4, 0.62f, 6.0f, SoundGroup::Sfx, false},
    /* ShotRevolver         */ {nullptr, 0, "", 4, 0.82f, 8.0f, SoundGroup::Sfx, false},
    /* ShotAa12             */ {nullptr, 0, "", 4, 0.76f, 7.0f, SoundGroup::Sfx, false},
    /* ShotAa12Suppressed   */ {nullptr, 0, "", 4, 0.76f, 6.0f, SoundGroup::Sfx, false},
    /* ShotP90              */ {nullptr, 0, "", 5, 0.54f, 6.0f, SoundGroup::Sfx, false},
    /* ShotP90Suppressed    */ {nullptr, 0, "", 5, 0.64f, 6.0f, SoundGroup::Sfx, false},
    /* ShotVector           */ {nullptr, 0, "", 6, 0.50f, 6.0f, SoundGroup::Sfx, false},
    /* ShotVectorSuppressed */ {nullptr, 0, "", 6, 0.60f, 6.0f, SoundGroup::Sfx, false},
    /* ShotCrossbow         */ {nullptr, 0, "", 3, 0.58f, 4.0f, SoundGroup::Sfx, false},
    /* HeadshotKill         */ {"headshot_kill", 2, ".wav", 3, 1.00f, 4.0f, SoundGroup::Hits, false},
    /* Streak               */ {"streak", 0, ".wav", 4, 0.72f, 4.0f, SoundGroup::Hits, false},
    /* Medal                */ {"medal", 0, ".wav", 4, 0.66f, 4.0f, SoundGroup::Hits, false},
    /* Heartbeat            */ {"heartbeat", 0, ".wav", 2, 0.82f, 4.0f, SoundGroup::Menu, false},
    /* HitmarkerArmor       */ {"hitmarker_armor", 2, ".wav", 4, 0.74f, 4.0f, SoundGroup::Hits, false},
    /* LevelUp              */ {"level_up", 0, ".wav", 2, 0.74f, 4.0f, SoundGroup::Menu, false},
    /* MagLow               */ {"magazine_low", 2, ".wav", 3, 0.60f, 4.0f, SoundGroup::Sfx, false},
    /* CasingBrass          */ {"casing_brass", 3, ".wav", 4, 0.50f, 4.0f, SoundGroup::Sfx, false},
    /* CasingShotgun        */ {"casing_buckshot", 2, ".wav", 3, 0.55f, 4.0f, SoundGroup::Sfx, false},
    /* ImpactMetal          */ {"impact_metal", 3, ".wav", 3, 0.68f, 7.0f, SoundGroup::Sfx, true},
    /* ImpactWood           */ {"impact_wood", 3, ".wav", 3, 0.65f, 6.0f, SoundGroup::Sfx, true},
    /* Ricochet             */ {"ricochet", 3, ".wav", 2, 0.56f, 9.0f, SoundGroup::Sfx, true},
    /* BulletWhizz          */ {"bullet_whizz", 3, ".wav", 3, 0.74f, 3.0f, SoundGroup::Sfx, false},
    /* BodyFall             */ {"body_fall", 3, ".wav", 3, 0.68f, 7.0f, SoundGroup::Sfx, true},
    /* WeaponDrop           */ {"weapon_drop", 2, ".wav", 3, 0.58f, 6.0f, SoundGroup::Sfx, true},
    /* ClothSprint          */ {"cloth_sprint", 3, ".wav", 2, 0.34f, 4.0f, SoundGroup::Sfx, false},
    /* Slide                */ {"slide", 2, ".wav", 2, 0.68f, 4.0f, SoundGroup::Sfx, false},
    /* MenuClick            */ {"menu_click", 0, ".wav", 3, 0.52f, 4.0f, SoundGroup::Menu, false},
    /* MenuHover            */ {"menu_hover", 0, ".wav", 2, 0.30f, 4.0f, SoundGroup::Menu, false},
    /* RackBack             */ {"rack_1", 0, ".wav", 2, 0.72f, 4.0f, SoundGroup::Sfx, false},
    /* RackForward          */ {"rack_2", 0, ".wav", 2, 0.74f, 4.0f, SoundGroup::Sfx, false},
    /* BreatheIn            */ {"breath_in", 0, ".wav", 1, 0.55f, 4.0f, SoundGroup::Sfx, false},
    /* BreatheOut           */ {"breath_out", 0, ".wav", 1, 0.65f, 4.0f, SoundGroup::Sfx, false},
    /* StingerWave          */ {"accent_wave", 0, ".ogg", 1, 0.82f, 4.0f, SoundGroup::Music, false},
    /* StingerEnd           */ {"accent_end", 0, ".ogg", 1, 0.86f, 4.0f, SoundGroup::Music, false},
    /* EnemyRadioContact    */ {"enemy_radio_contact", 7, ".wav", 2, 0.80f, 12.0f, SoundGroup::Sfx, true},
    /* EnemyRadioGrenade    */ {"enemy_radio_grenade", 5, ".wav", 2, 0.92f, 15.0f, SoundGroup::Sfx, true},
    /* EnemyRadioCombat     */ {"enemy_radio_combat", 10, ".wav", 2, 0.78f, 12.0f, SoundGroup::Sfx, true},
    /* EnemyGear            */ {"enemy_equipment", 3, ".wav", 3, 0.36f, 5.5f, SoundGroup::Sfx, true},
    /* EnemyPain            */ {"enemy_pain", 8, ".wav", 3, 0.66f, 10.0f, SoundGroup::Sfx, true},
    /* BomberScream         */ {nullptr, 0, "", 3, 0.96f, 18.0f, SoundGroup::Sfx, true},
    /* BomberCall           */ {nullptr, 0, "", 3, 0.96f, 18.0f, SoundGroup::Sfx, true},
    /* BomberBeep           */ {nullptr, 0, "", 3, 0.92f, 14.0f, SoundGroup::Sfx, false},
    /* JuggernautStep       */ {nullptr, 0, "", 4, 0.96f, 16.0f, SoundGroup::Sfx, true},
    /* JuggernautSpinup     */ {nullptr, 0, "", 3, 0.94f, 22.0f, SoundGroup::Sfx, true},
    /* JuggernautHorn       */ {nullptr, 0, "", 2, 0.90f, 28.0f, SoundGroup::Sfx, true},
    /* JuggernautShot       */ {nullptr, 0, "", 6, 0.84f, 18.0f, SoundGroup::Sfx, true},
    /* ArmorBreak           */ {nullptr, 0, "", 3, 1.00f, 4.0f, SoundGroup::Hits, false},
    /* WaveCountdown        */ {nullptr, 0, "", 2, 0.62f, 4.0f, SoundGroup::Menu, false},
    /* WaveCountdownUrgent  */ {nullptr, 0, "", 2, 0.72f, 4.0f, SoundGroup::Menu, false},
    /* LegacyShot           */ {"old_shot", 0, ".wav", 2, 0.55f, 6.0f, SoundGroup::Sfx, false},
    /* LegacyShotSmg        */ {"old_shot_smg", 0, ".wav", 2, 0.50f, 6.0f, SoundGroup::Sfx, false},
    /* LegacyShotShotgun    */ {"old_shot_buckshot", 0, ".wav", 2, 0.75f, 6.0f, SoundGroup::Sfx, false},
    /* LegacyShotPistol     */ {"old_shot_pistol", 0, ".wav", 2, 0.55f, 6.0f, SoundGroup::Sfx, false},
    /* LegacyHitmarker      */ {nullptr, 0, "", 2, 0.55f, 4.0f, SoundGroup::Hits, false},
    /* LegacyHeadshot       */ {nullptr, 0, "", 2, 0.60f, 4.0f, SoundGroup::Hits, false},
    /* LegacyKill           */ {nullptr, 0, "", 2, 0.65f, 4.0f, SoundGroup::Hits, false},
    /* LegacyHeadshotKill   */ {nullptr, 0, "", 2, 0.70f, 4.0f, SoundGroup::Hits, false},
    /* LegacyStreak         */ {nullptr, 0, "", 2, 0.45f, 4.0f, SoundGroup::Hits, false},
    /* LegacyMedal          */ {nullptr, 0, "", 2, 0.40f, 4.0f, SoundGroup::Hits, false},
    /* LegacyHeartbeat      */ {nullptr, 0, "", 2, 0.80f, 4.0f, SoundGroup::Menu, false},
    /* ShotRpg              */ {nullptr, 0, "", 3, 0.96f, 14.0f, SoundGroup::Sfx, true},
    /* MolotovBreak         */ {nullptr, 0, "", 3, 0.82f, 10.0f, SoundGroup::Sfx, true},
    /* FireCrackle          */ {nullptr, 0, "", 4, 0.46f, 8.0f, SoundGroup::Sfx, true},
    /* C4Stick              */ {nullptr, 0, "", 3, 0.65f, 5.0f, SoundGroup::Sfx, false},
    /* C4Detonate           */ {nullptr, 0, "", 2, 0.78f, 4.0f, SoundGroup::Sfx, false},
    /* ClaymorePlace        */ {nullptr, 0, "", 2, 0.68f, 5.0f, SoundGroup::Sfx, false},
    /* ClaymoreClick        */ {nullptr, 0, "", 3, 0.88f, 10.0f, SoundGroup::Sfx, true},
    /* StimInject           */ {nullptr, 0, "", 2, 0.76f, 4.0f, SoundGroup::Sfx, false},
    /* CrateDeploy          */ {nullptr, 0, "", 3, 0.78f, 8.0f, SoundGroup::Sfx, true},
    /* Blackout             */ {nullptr, 0, "", 1, 0.92f, 4.0f, SoundGroup::Menu, false},
    /* PowerRestore         */ {nullptr, 0, "", 1, 0.85f, 4.0f, SoundGroup::Menu, false},
    /* UavLaunch            */ {nullptr, 0, "", 2, 0.80f, 4.0f, SoundGroup::Menu, false},
    /* UavPulse             */ {nullptr, 0, "", 2, 0.45f, 4.0f, SoundGroup::Menu, false},
    /* MortarWhistle        */ {nullptr, 0, "", 4, 0.88f, 20.0f, SoundGroup::Sfx, true},
    /* LootDrop             */ {nullptr, 0, "", 3, 0.76f, 12.0f, SoundGroup::Hits, false},
    /* ContractStart        */ {nullptr, 0, "", 2, 0.82f, 4.0f, SoundGroup::Menu, false},
    /* ContractSuccess      */ {nullptr, 0, "", 2, 0.88f, 4.0f, SoundGroup::Hits, false},
    /* OverdriveActive      */ {nullptr, 0, "", 2, 0.86f, 4.0f, SoundGroup::Hits, false},
    /* PingSignal           */ {nullptr, 0, "", 4, 0.72f, 4.0f, SoundGroup::Menu, false},
    /* WorkbenchOpen        */ {nullptr, 0, "", 2, 0.42f, 4.0f, SoundGroup::Menu, false},
    /* WorkbenchClose       */ {nullptr, 0, "", 2, 0.38f, 4.0f, SoundGroup::Menu, false},
    /* PyroFlame            */ {"pyro_flame", 0, ".wav", 4, 0.84f, 12.0f, SoundGroup::Sfx, true},
    /* PyroTankExplosion    */ {"pyro_tank_explosion", 0, ".wav", 3, 1.00f, 24.0f, SoundGroup::Sfx, true},
    /* PhantomTeleport      */ {"phantom_teleport", 0, ".wav", 3, 1.00f, 18.0f, SoundGroup::Sfx, true},
    /* PhantomKatanaDraw    */ {"phantom_katana_draw", 0, ".wav", 3, 0.94f, 14.0f, SoundGroup::Sfx, true},
    /* PhantomKatanaSlash   */ {"phantom_katana_slash", 0, ".wav", 3, 0.96f, 14.0f, SoundGroup::Sfx, true},
    /* SentryDeploy         */ {"sentry_deploy", 0, ".wav", 3, 0.88f, 14.0f, SoundGroup::Sfx, true},
    /* SentryTarget         */ {"sentry_target", 0, ".wav", 4, 0.88f, 18.0f, SoundGroup::Sfx, false},
    /* SentryShot           */ {"sentry_shot", 0, ".wav", 6, 0.82f, 16.0f, SoundGroup::Sfx, true},
    /* DroneExplosion       */ {"drone_explosion", 0, ".wav", 3, 0.95f, 18.0f, SoundGroup::Sfx, true},
    /* EmpExplosion         */ {"emp_explosion", 0, ".wav", 3, 0.96f, 20.0f, SoundGroup::Sfx, true},
    /* ShotFlamethrower     */ {"pyro_flame", 0, ".wav", 6, 0.58f, 10.0f, SoundGroup::Sfx, true},
    /* VexAnnounce          */ {nullptr, 0, "", 2, 0.96f, 4.0f, SoundGroup::Menu, false},
    /* VexThrusters         */ {nullptr, 0, "", 2, 0.92f, 28.0f, SoundGroup::Sfx, true},
    /* VexLanding           */ {nullptr, 0, "", 2, 1.00f, 30.0f, SoundGroup::Sfx, true},
    /* VexPhaseChange       */ {nullptr, 0, "", 2, 0.98f, 26.0f, SoundGroup::Sfx, true},
    /* VexOverdrive         */ {nullptr, 0, "", 2, 0.96f, 26.0f, SoundGroup::Sfx, false},
    /* VexLaser             */ {nullptr, 0, "", 3, 0.96f, 24.0f, SoundGroup::Sfx, false},
    /* VexFlare             */ {nullptr, 0, "", 3, 0.88f, 18.0f, SoundGroup::Sfx, true},
    /* VexRockets           */ {nullptr, 0, "", 3, 0.96f, 24.0f, SoundGroup::Sfx, false},
    /* VexBlackoutHack      */ {nullptr, 0, "", 2, 0.96f, 4.0f, SoundGroup::Menu, false},
    /* VexShieldOverload    */ {nullptr, 0, "", 2, 0.94f, 22.0f, SoundGroup::Sfx, false},
    /* VexShieldBreak       */ {nullptr, 0, "", 2, 0.98f, 24.0f, SoundGroup::Sfx, false},
    /* VexModuleDestroyed   */ {nullptr, 0, "", 3, 1.00f, 24.0f, SoundGroup::Sfx, false},
    /* VexExoJump           */ {nullptr, 0, "", 2, 0.96f, 24.0f, SoundGroup::Sfx, true},
    /* VexBodyguardCall     */ {nullptr, 0, "", 2, 0.94f, 4.0f, SoundGroup::Menu, false},
    /* VexDefeated          */ {nullptr, 0, "", 2, 0.98f, 4.0f, SoundGroup::Menu, false},
    /* PhantomShurikenThrow */ {nullptr, 0, "", 4, 0.92f, 18.0f, SoundGroup::Sfx, true},
    /* EmpCrackle           */ {nullptr, 0, "", 2, 0.44f, 4.0f, SoundGroup::Sfx, false},
    /* MedicDeploy          */ {nullptr, 0, "", 2, 0.80f, 8.0f, SoundGroup::Sfx, false},
    /* MedicHum             */ {nullptr, 0, "", 2, 0.40f, 6.0f, SoundGroup::Sfx, false},
    /* SpecialMagLoad       */ {nullptr, 0, "", 2, 0.80f, 4.0f, SoundGroup::Sfx, false},
    /* SpecialMagShot       */ {nullptr, 0, "", 4, 0.70f, 8.0f, SoundGroup::Sfx, false},
    /* AdrenalineStandUp    */ {nullptr, 0, "", 2, 0.90f, 4.0f, SoundGroup::Sfx, false},
    /* JammerFlyover        */ {nullptr, 0, "", 2, 0.90f, 4.0f, SoundGroup::Sfx, false},
    /* JammerWave           */ {nullptr, 0, "", 2, 0.95f, 4.0f, SoundGroup::Sfx, false},
    /* NapalmApproach       */ {nullptr, 0, "", 2, 0.90f, 30.0f, SoundGroup::Sfx, false},
    /* NapalmImpact         */ {nullptr, 0, "", 3, 1.00f, 30.0f, SoundGroup::Sfx, true},
    /* NapalmBurn           */ {nullptr, 0, "", 6, 0.55f, 18.0f, SoundGroup::Sfx, true},
    /* PlayerSentryDeploy   */ {nullptr, 0, "", 2, 0.80f, 10.0f, SoundGroup::Sfx, false},
    /* PlayerSentryShot     */ {nullptr, 0, "", 5, 0.60f, 10.0f, SoundGroup::Sfx, false},
    /* PlayerSentryBreak    */ {nullptr, 0, "", 2, 0.85f, 12.0f, SoundGroup::Sfx, false},
    /* HunterDroneLaunch    */ {nullptr, 0, "", 3, 0.70f, 8.0f, SoundGroup::Sfx, false},
    /* HunterDroneWhir      */ {nullptr, 0, "", 3, 0.45f, 8.0f, SoundGroup::Sfx, false},
    /* HunterDroneExplosion */ {nullptr, 0, "", 3, 0.95f, 20.0f, SoundGroup::Sfx, false},
    /* SuitEquip            */ {nullptr, 0, "", 2, 0.90f, 4.0f, SoundGroup::Sfx, false},
    /* SuitUnequip          */ {nullptr, 0, "", 2, 0.80f, 4.0f, SoundGroup::Sfx, false},
    /* SuitStep             */ {nullptr, 0, "", 3, 0.60f, 8.0f, SoundGroup::Sfx, false},
    /* MinigunSpinup        */ {nullptr, 0, "", 1, 0.80f, 10.0f, SoundGroup::Sfx, false},
    /* MinigunShot          */ {nullptr, 0, "", 6, 0.62f, 10.0f, SoundGroup::Sfx, false},
    /* MinigunSpindown      */ {nullptr, 0, "", 1, 0.70f, 10.0f, SoundGroup::Sfx, false},
    /* MinigunEmpty         */ {nullptr, 0, "", 2, 0.70f, 4.0f, SoundGroup::Sfx, false},
    /* BossJuggernautSpawn  */ {"boss_juggernaut_spawn", 1, ".wav", 1, 0.96f, 26.0f, SoundGroup::Sfx, true},
    /* BossJuggernautMinigun*/ {"boss_juggernaut_minigun", 2, ".wav", 1, 0.96f, 24.0f, SoundGroup::Sfx, true},
    /* BossJuggernautCombat */ {"boss_juggernaut_combat", 1, ".wav", 1, 0.92f, 22.0f, SoundGroup::Sfx, true},
    /* BossJuggernautHelmet */ {"boss_juggernaut_helmet", 1, ".wav", 1, 0.98f, 26.0f, SoundGroup::Sfx, true},
    /* BossJuggernautDeath  */ {"boss_juggernaut_death", 1, ".wav", 1, 0.98f, 28.0f, SoundGroup::Sfx, true},
    /* BossPyroSpawn        */ {"boss_pyro_spawn", 1, ".wav", 1, 0.96f, 24.0f, SoundGroup::Sfx, true},
    /* BossPyroFlame        */ {"boss_pyro_flame", 1, ".wav", 1, 0.94f, 22.0f, SoundGroup::Sfx, true},
    /* BossPyroGrenade      */ {"boss_pyro_grenade", 2, ".wav", 1, 0.96f, 24.0f, SoundGroup::Sfx, true},
    /* BossPyroTank         */ {"boss_pyro_tank", 1, ".wav", 1, 1.00f, 28.0f, SoundGroup::Sfx, true},
    /* BossPyroDeath        */ {"boss_pyro_death", 1, ".wav", 1, 0.96f, 26.0f, SoundGroup::Sfx, true},
    /* BossPhantomSpawn     */ {"boss_phantom_spawn", 1, ".wav", 1, 0.94f, 22.0f, SoundGroup::Sfx, false},
    /* BossPhantomTeleport  */ {"boss_phantom_teleport", 2, ".wav", 1, 1.00f, 18.0f, SoundGroup::Sfx, false},
    /* BossPhantomKatana    */ {"boss_phantom_katana", 1, ".wav", 1, 0.98f, 18.0f, SoundGroup::Sfx, false},
    /* BossPhantomCombat    */ {"boss_phantom_combat", 1, ".wav", 1, 0.92f, 22.0f, SoundGroup::Sfx, true},
    /* BossPhantomDeath     */ {"boss_phantom_death", 1, ".wav", 1, 0.96f, 24.0f, SoundGroup::Sfx, false},
    /* BossTechnicianSpawn  */ {"boss_technician_spawn", 1, ".wav", 1, 0.94f, 24.0f, SoundGroup::Sfx, true},
    /* BossTechnicianSentry */ {"boss_technician_sentry", 1, ".wav", 1, 0.94f, 24.0f, SoundGroup::Sfx, true},
    /* BossTechnicianEmp    */ {"boss_technician_emp", 1, ".wav", 1, 0.96f, 26.0f, SoundGroup::Sfx, true},
    /* BossTechnicianDrone  */ {"boss_technician_drone", 1, ".wav", 1, 1.00f, 28.0f, SoundGroup::Sfx, true},
    /* BossTechnicianDeath  */ {"boss_technician_death", 1, ".wav", 1, 0.96f, 26.0f, SoundGroup::Sfx, true},
    /* BossVexLanding       */ {"boss_vex_landing", 1, ".wav", 1, 1.00f, 40.0f, SoundGroup::Sfx, false},
    /* BossVexLaser         */ {"boss_vex_laser", 1, ".wav", 1, 0.96f, 36.0f, SoundGroup::Sfx, false},
    /* BossVexPhase2        */ {"boss_vex_phase2", 1, ".wav", 1, 1.00f, 40.0f, SoundGroup::Sfx, false},
    /* BossVexRockets       */ {"boss_vex_rockets", 1, ".wav", 1, 0.98f, 36.0f, SoundGroup::Sfx, false},
    /* BossVexShield        */ {"boss_vex_shield", 1, ".wav", 1, 0.96f, 36.0f, SoundGroup::Sfx, false},
    /* BossVexBlackout      */ {"boss_vex_blackout", 1, ".wav", 1, 1.00f, 40.0f, SoundGroup::Sfx, false},
    /* BossVexPhase3        */ {"boss_vex_phase3", 1, ".wav", 1, 1.00f, 40.0f, SoundGroup::Sfx, false},
    /* BossVexBodyguards    */ {"boss_vex_bodyguards", 1, ".wav", 1, 1.00f, 40.0f, SoundGroup::Sfx, false},
    /* BossVexModule        */ {"boss_vex_module", 1, ".wav", 1, 0.98f, 38.0f, SoundGroup::Sfx, false},
    /* BossVexDeath         */ {"boss_vex_death", 1, ".wav", 1, 1.00f, 40.0f, SoundGroup::Sfx, false},
    /* OverdriveKlaxon      */ {nullptr, 0, "", 2, 0.96f, 4.0f, SoundGroup::Menu, false},
    /* EvacFlare            */ {nullptr, 0, "", 2, 0.92f, 24.0f, SoundGroup::Sfx, false},
    /* EvacVictory          */ {nullptr, 0, "", 1, 0.96f, 4.0f, SoundGroup::Menu, false},
    /* RadioCrackle         */ {nullptr, 0, "", 3, 0.56f, 4.0f, SoundGroup::Menu, false},
    /* MutatorAnnounce      */ {nullptr, 0, "", 2, 0.90f, 4.0f, SoundGroup::Menu, false},
    /* MidWaveFeverStart    */ {nullptr, 0, "", 2, 0.94f, 4.0f, SoundGroup::Menu, false},
    /* MidWavePowerDown     */ {nullptr, 0, "", 2, 0.86f, 4.0f, SoundGroup::Menu, false},
    /* RouletteSwap         */ {nullptr, 0, "", 2, 0.84f, 4.0f, SoundGroup::Menu, false},
    /* UpgradeDraftOpen     */ {nullptr, 0, "", 1, 0.90f, 4.0f, SoundGroup::Menu, false},
    /* UpgradeSelect        */ {nullptr, 0, "", 2, 0.92f, 4.0f, SoundGroup::Menu, false},
    /* UpgradeLost          */ {nullptr, 0, "", 1, 0.88f, 4.0f, SoundGroup::Menu, false},
    /* ChainLightningZap    */ {nullptr, 0, "", 4, 0.82f, 22.0f, SoundGroup::Sfx, false},
    /* UpgradeShockwave     */ {nullptr, 0, "", 2, 0.96f, 28.0f, SoundGroup::Sfx, false},
    /* CrateSpawnSonar      */ {nullptr, 0, "", 2, 0.88f, 36.0f, SoundGroup::Sfx, false},
    /* CrateRouletteTick    */ {nullptr, 0, "", 4, 0.84f, 20.0f, SoundGroup::Menu, false},
    /* CrateJackpot         */ {nullptr, 0, "", 2, 0.96f, 4.0f, SoundGroup::Menu, false},
    /* CrateClownBuzzer     */ {nullptr, 0, "", 2, 0.96f, 24.0f, SoundGroup::Sfx, false},
    /* CrateTrollSting      */ {nullptr, 0, "", 2, 0.92f, 4.0f, SoundGroup::Menu, false},
    /* PeaShooterPlop       */ {nullptr, 0, "", 4, 0.86f, 16.0f, SoundGroup::Sfx, false},
    /* DuelGong             */ {nullptr, 0, "", 2, 0.94f, 4.0f, SoundGroup::Menu, false},
    /* DuelLeadPing         */ {nullptr, 0, "", 2, 0.86f, 4.0f, SoundGroup::Menu, false},
    /* DuelTick             */ {nullptr, 0, "", 4, 0.84f, 4.0f, SoundGroup::Menu, false},
    /* DuelVictory          */ {nullptr, 0, "", 2, 0.96f, 4.0f, SoundGroup::Menu, false},
    /* DuelRoastCue         */ {nullptr, 0, "", 2, 0.90f, 4.0f, SoundGroup::Menu, false},
    /* TacticalNukeBlast    */ {nullptr, 0, "", 2, 0.98f, 65.0f, SoundGroup::Sfx, false},
    /* VexCannonShot        */ {nullptr, 0, "", 4, 0.92f, 45.0f, SoundGroup::Sfx, false},
    /* ShotScarH            */ {nullptr, 0, "", 5, 0.72f, 9.0f, SoundGroup::Sfx, false},
    /* ShotScarHSuppressed  */ {nullptr, 0, "", 5, 0.72f, 8.0f, SoundGroup::Sfx, true},
    /* CryoBurst            */ {nullptr, 0, "", 3, 0.90f, 18.0f, SoundGroup::Sfx, true},
    /* ThrowingKnifeThrow   */ {nullptr, 0, "", 3, 0.62f, 4.0f, SoundGroup::Sfx, false},
    /* ThrowingKnifeStick   */ {nullptr, 0, "", 4, 0.76f, 8.0f, SoundGroup::Sfx, true},
    /* K9BarkEnemy          */ {nullptr, 0, "", 4, 0.94f, 22.0f, SoundGroup::Sfx, true},
    /* K9Growl              */ {nullptr, 0, "", 4, 0.90f, 16.0f, SoundGroup::Sfx, true},
    /* K9Bite               */ {nullptr, 0, "", 4, 0.92f, 12.0f, SoundGroup::Sfx, true},
    /* K9DeployWhistle      */ {nullptr, 0, "", 2, 0.95f, 16.0f, SoundGroup::Sfx, false},
    /* K9BarkFriendly       */ {nullptr, 0, "", 4, 0.80f, 18.0f, SoundGroup::Sfx, true},
    /* K9Whine              */ {nullptr, 0, "", 3, 0.84f, 16.0f, SoundGroup::Sfx, true},
    /* ShotBrowning725      */ {nullptr, 0, "", 5, 0.84f, 10.0f, SoundGroup::Sfx, false},
    /* ShotBrowning725Supp  */ {nullptr, 0, "", 5, 0.74f, 8.0f, SoundGroup::Sfx, true},
    /* ShotKar98k           */ {nullptr, 0, "", 4, 0.86f, 12.0f, SoundGroup::Sfx, false},
    /* ShotKar98kSuppressed */ {nullptr, 0, "", 4, 0.76f, 9.0f, SoundGroup::Sfx, true},
    /* StreakTierMid        */ {nullptr, 0, "", 3, 0.76f, 4.0f, SoundGroup::Hits, false},
    /* StreakTierHigh       */ {nullptr, 0, "", 3, 0.82f, 4.0f, SoundGroup::Hits, false},
    /* StreakTierMythic     */ {nullptr, 0, "", 3, 0.88f, 4.0f, SoundGroup::Hits, false},
    /* ShotMk14Ebr          */ {nullptr, 0, "", 5, 0.84f, 11.0f, SoundGroup::Sfx, false},
    /* ShotMk14EbrSupp      */ {nullptr, 0, "", 5, 0.74f, 8.0f, SoundGroup::Sfx, true},
    /* ShotFnFal            */ {nullptr, 0, "", 5, 0.84f, 11.0f, SoundGroup::Sfx, false},
    /* ShotFnFalSupp        */ {nullptr, 0, "", 5, 0.74f, 8.0f, SoundGroup::Sfx, true},
    /* ShotBarrettM82       */ {nullptr, 0, "", 4, 0.92f, 16.0f, SoundGroup::Sfx, false},
    /* ShotBarrettM82Supp   */ {nullptr, 0, "", 4, 0.78f, 10.0f, SoundGroup::Sfx, true},
    /* ShotPkpPecheneg      */ {nullptr, 0, "", 6, 0.84f, 12.0f, SoundGroup::Sfx, false},
    /* ShotPkpPechenegSupp  */ {nullptr, 0, "", 6, 0.74f, 9.0f, SoundGroup::Sfx, true},
    /* ShotMg4              */ {nullptr, 0, "", 6, 0.80f, 10.0f, SoundGroup::Sfx, false},
    /* ShotMg4Supp          */ {nullptr, 0, "", 6, 0.72f, 8.0f, SoundGroup::Sfx, true},
    /* A10JetPass           */ {nullptr, 0, "", 2, 0.96f, 45.0f, SoundGroup::Sfx, false},
    /* A10Impacts           */ {nullptr, 0, "", 6, 0.94f, 34.0f, SoundGroup::Sfx, true},
    /* A10Brrrt             */ {nullptr, 0, "", 2, 1.00f, 65.0f, SoundGroup::Sfx, false},
    /* FortressRailgun      */ {nullptr, 0, "", 4, 0.96f, 34.0f, SoundGroup::Sfx, true},
    /* FortressHowitzer     */ {nullptr, 0, "", 4, 0.98f, 40.0f, SoundGroup::Sfx, true},
    /* FortressCiws         */ {nullptr, 0, "", 6, 0.86f, 28.0f, SoundGroup::Sfx, true},
    /* FortressMlrs         */ {nullptr, 0, "", 4, 0.94f, 32.0f, SoundGroup::Sfx, true},
    /* FortressHelios       */ {nullptr, 0, "", 4, 0.84f, 26.0f, SoundGroup::Sfx, true},
    /* FortressTesla        */ {nullptr, 0, "", 5, 0.86f, 22.0f, SoundGroup::Sfx, true},
    /* FortressAutocannon   */ {nullptr, 0, "", 6, 0.78f, 18.0f, SoundGroup::Sfx, true},
    /* FortressSniper       */ {nullptr, 0, "", 4, 0.88f, 24.0f, SoundGroup::Sfx, true},
    /* FortressFlak         */ {nullptr, 0, "", 5, 0.88f, 20.0f, SoundGroup::Sfx, true},
    /* FortressCollapse     */ {nullptr, 0, "", 4, 1.00f, 36.0f, SoundGroup::Sfx, true},
    /* FortressEmpZap       */ {nullptr, 0, "", 4, 0.92f, 24.0f, SoundGroup::Sfx, true},
    /* FortressUnderAttack  */ {nullptr, 0, "", 2, 0.84f, 4.0f, SoundGroup::Menu, false},
};
static_assert(sizeof(PLANS) / sizeof(PLANS[0]) == static_cast<std::size_t>(SoundId::COUNT),
              "PLANS must have exactly SoundId::COUNT entries");

bool isHighPriority(SoundId s) {
    switch (s) {
    case SoundId::Kill:
    case SoundId::HeadshotKill:
    case SoundId::Streak:
    case SoundId::StreakTierMid:
    case SoundId::StreakTierHigh:
    case SoundId::StreakTierMythic:
    case SoundId::LevelUp:
    case SoundId::Detected:
    case SoundId::EnemyRadioGrenade:
    case SoundId::JuggernautHorn:
    case SoundId::JuggernautSpinup:
    case SoundId::ArmorBreak:
    case SoundId::Blackout:
    case SoundId::ContractStart:
    case SoundId::ContractSuccess:
    case SoundId::OverdriveActive:
    case SoundId::OverdriveKlaxon:
    case SoundId::EvacVictory:
    case SoundId::MutatorAnnounce:
    case SoundId::MidWaveFeverStart:
    case SoundId::MidWavePowerDown:
    case SoundId::UpgradeDraftOpen:
    case SoundId::UpgradeSelect:
    case SoundId::UpgradeLost:
    case SoundId::UpgradeShockwave:
    case SoundId::CrateSpawnSonar:
    case SoundId::CrateRouletteTick:
    case SoundId::CrateJackpot:
    case SoundId::CrateClownBuzzer:
    case SoundId::CrateTrollSting:
    case SoundId::DuelGong:
    case SoundId::DuelLeadPing:
    case SoundId::DuelTick:
    case SoundId::DuelVictory:
    case SoundId::DuelRoastCue:
    case SoundId::TacticalNukeBlast:
    case SoundId::A10JetPass:
    case SoundId::A10Impacts:
    case SoundId::A10Brrrt:
    case SoundId::FortressRailgun:
    case SoundId::FortressHowitzer:
    case SoundId::FortressCollapse:
    case SoundId::FortressUnderAttack:
    case SoundId::PyroTankExplosion:
    case SoundId::PhantomTeleport:
    case SoundId::PhantomKatanaDraw:
    case SoundId::PhantomKatanaSlash:
    case SoundId::PhantomShurikenThrow:
    case SoundId::SentryTarget:
    case SoundId::DroneExplosion:
    case SoundId::EmpExplosion:
    case SoundId::VexAnnounce:
    case SoundId::VexLanding:
    case SoundId::VexPhaseChange:
    case SoundId::VexOverdrive:
    case SoundId::VexLaser:
    case SoundId::VexRockets:
    case SoundId::VexBlackoutHack:
    case SoundId::VexShieldOverload:
    case SoundId::VexShieldBreak:
    case SoundId::VexModuleDestroyed:
    case SoundId::VexExoJump:
    case SoundId::VexBodyguardCall:
    case SoundId::VexDefeated:
    case SoundId::BossJuggernautSpawn:
    case SoundId::BossJuggernautMinigun:
    case SoundId::BossJuggernautCombat:
    case SoundId::BossJuggernautHelmet:
    case SoundId::BossJuggernautDeath:
    case SoundId::BossPyroSpawn:
    case SoundId::BossPyroFlame:
    case SoundId::BossPyroGrenade:
    case SoundId::BossPyroTank:
    case SoundId::BossPyroDeath:
    case SoundId::BossPhantomSpawn:
    case SoundId::BossPhantomTeleport:
    case SoundId::BossPhantomKatana:
    case SoundId::BossPhantomCombat:
    case SoundId::BossPhantomDeath:
    case SoundId::BossTechnicianSpawn:
    case SoundId::BossTechnicianSentry:
    case SoundId::BossTechnicianEmp:
    case SoundId::BossTechnicianDrone:
    case SoundId::BossTechnicianDeath:
    case SoundId::BossVexLanding:
    case SoundId::BossVexLaser:
    case SoundId::BossVexPhase2:
    case SoundId::BossVexRockets:
    case SoundId::BossVexShield:
    case SoundId::BossVexBlackout:
    case SoundId::BossVexPhase3:
    case SoundId::BossVexBodyguards:
    case SoundId::BossVexModule:
    case SoundId::BossVexDeath:
        return true;
    default:
        return false;
    }
}

// Suppressed shots are derived from the normal recording of the same weapon.
SoundId suppressedSource(SoundId sound) {
    switch (sound) {
    case SoundId::ShotSuppressed: return SoundId::Shot;
    case SoundId::ShotSmgSuppressed: return SoundId::ShotSmg;
    case SoundId::ShotShotgunSuppressed: return SoundId::ShotShotgun;
    case SoundId::ShotPistolSuppressed: return SoundId::ShotPistol;
    case SoundId::ShotSniperSuppressed: return SoundId::ShotSniper;
    case SoundId::ShotLmgSuppressed: return SoundId::ShotLmg;
    case SoundId::ShotDmrSuppressed: return SoundId::ShotDmr;
    case SoundId::ShotDeagleSuppressed: return SoundId::ShotDeagle;
    case SoundId::ShotAa12Suppressed: return SoundId::ShotAa12;
    case SoundId::ShotP90Suppressed: return SoundId::ShotP90;
    case SoundId::ShotVectorSuppressed: return SoundId::ShotVector;
    case SoundId::ShotScarHSuppressed: return SoundId::ShotScarH;
    case SoundId::ShotBrowning725Suppressed: return SoundId::ShotBrowning725;
    case SoundId::ShotKar98kSuppressed: return SoundId::ShotKar98k;
    case SoundId::ShotMk14EbrSuppressed: return SoundId::ShotMk14Ebr;
    case SoundId::ShotFnFalSuppressed: return SoundId::ShotFnFal;
    case SoundId::ShotBarrettM82Suppressed: return SoundId::ShotBarrettM82;
    case SoundId::ShotPkpPechenegSuppressed: return SoundId::ShotPkpPecheneg;
    case SoundId::ShotMg4Suppressed: return SoundId::ShotMg4;
    default: return SoundId::COUNT;
    }
}

bool loadFile(const std::string& path, SoundBuffer* buf) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, RATE);
    ma_uint64 length = 0;
    void* data = nullptr;
    if (ma_decode_file(path.c_str(), &cfg, &length, &data) != MA_SUCCESS || !data || length == 0) {
        if (data) ma_free(data, nullptr);
        return false;
    }
    const int ch = static_cast<int>(cfg.channels);
    const float* values = static_cast<const float*>(data);
    buf->channels = ch;
    buf->data.assign(values, values + length * static_cast<ma_uint64>(ch));
    ma_free(data, nullptr);
    return true;
}

struct Voice {
    ma_audio_buffer buffer{};
    ma_sound sound{};
    bool ready = false;
    bool testToneRan = false;
};

struct SoundData {
    std::vector<SoundBuffer> variants;
    std::vector<std::vector<std::unique_ptr<Voice>>> voices;       // normal / clear path
    std::vector<std::vector<std::unique_ptr<Voice>>> muffledVoices; // muffled path (behind walls / distant)
    std::size_t nextVariant = 0;
    std::vector<std::size_t> nextVoice;
    std::vector<std::size_t> nextMuffledVoice;
};

} // namespace

struct Audio::Impl {
    ma_context context{};
    bool contextReady = false;
    ma_engine engine{};
    bool engineReady = false;
    std::string soundDir;
    float volume = 1.0f;
    bool muted = false;
    float groups[static_cast<int>(SoundGroup::COUNT)] = {1.0f, 1.0f, 1.0f, 1.0f};

    // Full audio graph (wired in start()):
    // worldClear  --bus0(1.0)--> healthSplitter --bus0/bus1(lpf)--> groupMeters[Sfx] --+
    //             --bus1(rev)--> reverbNode --> reverbMeter --> healthSplitter         |
    // worldMuffled --> muffledSplitter --bus0(1.0)--> healthSplitter                   +--> limiter --> endpoint
    //                                  --bus1(max(rev,0.28))--> reverbNode             |
    // Hits / Music / Menu ----------------------------------------> groupMeters[...] --+
    LimiterNode limiter{};
    MeterNode groupMeters[static_cast<int>(SoundGroup::COUNT)]{};
    MeterNode reverbMeter{};
    ma_splitter_node healthSplitter{};
    ma_lpf_node healthLpf{};
    ma_splitter_node worldClear{};
    ma_lpf_node worldMuffled{};
    ma_splitter_node muffledSplitter{};
    ma_reverb_node reverbNode{};

    bool limiterReady = false;
    bool groupsReady = false;
    bool healthReady = false;
    bool roomReady = false;
    bool reverbReady = false;

    Vec3 listenerPos{};
    float reverbAmount = 0.05f;
    float duckRem = 0.0f;      // brief ducking of Sfx when a high-priority sound or Overdrive alarm plays
    float duckDelay = 0.0f;
    float duckLevel = 0.78f;
    float musicDuckRem = 0.0f; // optional ducking of Music during critical alarms
    float musicDuckDelay = 0.0f;
    float musicDuckLevel = 0.60f;
    float silenceRem = 0.0f;   // brief pre-klaxon silence window (ambient & combat music muted)

    struct LoopStream {
        ma_sound sound{};
        bool ready = false;
        bool playing = false;
        float level = 0.0f;
        float target = 0.0f;
        float baseVolume = 0.25f;
    };
    struct BufferLoop {
        SoundBuffer pcm;
        ma_audio_buffer buffer{};
        ma_sound sound{};
        bool ready = false;
        bool playing = false;
        float level = 0.0f;
        float target = 0.0f;
        float pitch = 1.0f;
        float targetPitch = 1.0f;
        float baseVolume = 0.78f;
    };
    LoopStream ambient[3]{};        // wind, industrial, hall
    LoopStream music{};             // menu & workbench music ("Pondering the Cosmos")
    LoopStream overdriveMusicStream{}; // optional studio Overdrive track (music_overdrive.ogg)
    LoopStream bossMusic{};         // optional studio Boss track (music_boss.ogg)
    BufferLoop overdriveMusic{};    // procedural fallback when music_overdrive.ogg is absent
    bool ambientReady = false;
    bool musicReady = false;
    bool musicActive = false;
    bool overdriveMusicActive = false;
    bool overdriveMusicIntense = false;
    bool bossMusicActive = false;
    bool bossMusicFinal = false;

    SoundData sounds[static_cast<int>(SoundId::COUNT)];
    AudioStatus status;
};

Audio::Audio() = default;

Audio::~Audio() {
    shutdown();
}

std::vector<std::string> Audio::outputDevices() {
    std::vector<std::string> list;
    ma_context ctx{};
    if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) return list;
    ma_device_info* playback = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&ctx, &playback, &count, nullptr, nullptr) == MA_SUCCESS && playback) {
        for (ma_uint32 i = 0; i < count; ++i) {
            if (playback[i].name[0] != '\0') list.emplace_back(playback[i].name);
        }
    }
    ma_context_uninit(&ctx);
    return list;
}

bool Audio::start(const std::string& soundDir, std::string* error, const std::string& deviceName) {
    shutdown();
    impl_ = new Impl();
    impl_->soundDir = soundDir;

    ma_engine_config cfg = ma_engine_config_init();
    cfg.listenerCount = 1;
    cfg.channels = CHANNELS;
    cfg.sampleRate = RATE;
    cfg.periodSizeInMilliseconds = 10;

    // Look up selected output device. If disconnected, fall back to system default.
    ma_device_id selectedId{};
    if (!deviceName.empty() && ma_context_init(nullptr, 0, nullptr, &impl_->context) == MA_SUCCESS) {
        impl_->contextReady = true;
        ma_device_info* playback = nullptr;
        ma_uint32 count = 0;
        if (ma_context_get_devices(&impl_->context, &playback, &count, nullptr, nullptr) == MA_SUCCESS && playback) {
            for (ma_uint32 i = 0; i < count; ++i) {
                if (deviceName == playback[i].name) {
                    selectedId = playback[i].id;
                    cfg.pContext = &impl_->context;
                    cfg.pPlaybackDeviceID = &selectedId;
                    break;
                }
            }
        }
        if (!cfg.pPlaybackDeviceID) {
            ma_context_uninit(&impl_->context);
            impl_->contextReady = false;
        }
    }

    if (ma_engine_init(&cfg, &impl_->engine) != MA_SUCCESS) {
        const bool hadDevice = cfg.pPlaybackDeviceID != nullptr;
        if (impl_->contextReady) {
            ma_context_uninit(&impl_->context);
            impl_->contextReady = false;
        }
        if (hadDevice) {
            cfg.pContext = nullptr;
            cfg.pPlaybackDeviceID = nullptr;
        }
        if (!hadDevice || ma_engine_init(&cfg, &impl_->engine) != MA_SUCCESS) {
            if (error) *error = "No audio output device found.";
            delete impl_;
            impl_ = nullptr;
            return false;
        }
    }
    impl_->engineReady = true;
    AudioStatus& s = impl_->status;

    ma_node_graph* graph = ma_engine_get_node_graph(&impl_->engine);
    const ma_uint32 rate = ma_engine_get_sample_rate(&impl_->engine);
    ma_node* endpoint = ma_engine_get_endpoint(&impl_->engine);

    // 1. Master limiter directly before endpoint
    if (initLimiter(graph, impl_->limiter) &&
        ma_node_attach_output_bus(&impl_->limiter.base, 0, endpoint, 0) == MA_SUCCESS) {
        impl_->limiterReady = true;
    }
    ma_node* masterInput = impl_->limiterReady ? static_cast<ma_node*>(&impl_->limiter.base) : endpoint;

    // 2. Four group buses (Sfx, Hits, Music, Menu) -> master limiter
    bool allGroupsOk = true;
    for (int g = 0; g < static_cast<int>(SoundGroup::COUNT); ++g) {
        if (!initMeter(graph, impl_->groupMeters[g]) ||
            ma_node_attach_output_bus(&impl_->groupMeters[g].base, 0, masterInput, 0) != MA_SUCCESS) {
            allGroupsOk = false;
        }
    }
    impl_->groupsReady = allGroupsOk;
    ma_node* sfxInput = impl_->groupsReady
                            ? static_cast<ma_node*>(&impl_->groupMeters[static_cast<int>(SoundGroup::Sfx)].base)
                            : masterInput;

    // 3. Low-health muffle (splitter + 700 Hz lowpass -> Sfx bus)
    {
        ma_splitter_node_config sc = ma_splitter_node_config_init(CHANNELS);
        ma_lpf_node_config lc = ma_lpf_node_config_init(CHANNELS, rate, 700.0, 2);
        if (ma_splitter_node_init(graph, &sc, nullptr, &impl_->healthSplitter) == MA_SUCCESS) {
            if (ma_lpf_node_init(graph, &lc, nullptr, &impl_->healthLpf) == MA_SUCCESS) {
                const bool ok = ma_node_attach_output_bus(&impl_->healthSplitter, 0, sfxInput, 0) == MA_SUCCESS &&
                                ma_node_attach_output_bus(&impl_->healthSplitter, 1, &impl_->healthLpf, 0) == MA_SUCCESS &&
                                ma_node_attach_output_bus(&impl_->healthLpf, 0, sfxInput, 0) == MA_SUCCESS;
                ma_node_set_output_bus_volume(&impl_->healthSplitter, 0, 1.0f);
                ma_node_set_output_bus_volume(&impl_->healthSplitter, 1, 0.0f);
                if (ok) {
                    impl_->healthReady = true;
                } else {
                    ma_lpf_node_uninit(&impl_->healthLpf, nullptr);
                    ma_splitter_node_uninit(&impl_->healthSplitter, nullptr);
                }
            } else {
                ma_splitter_node_uninit(&impl_->healthSplitter, nullptr);
            }
        }
    }
    ma_node* worldTarget = impl_->healthReady ? static_cast<ma_node*>(&impl_->healthSplitter) : sfxInput;

    // 4. Room reverb (verblib / ma_reverb_node) + clear/muffled paths (for reverb, distance & wall occlusion)
    {
        ma_splitter_node_config clearCfg = ma_splitter_node_config_init(CHANNELS);
        ma_lpf_node_config muffleLpfCfg = ma_lpf_node_config_init(CHANNELS, rate, 920.0, 2);
        ma_splitter_node_config muffleCfg = ma_splitter_node_config_init(CHANNELS);
        ma_reverb_node_config revCfg = ma_reverb_node_config_init(CHANNELS, rate);

        const bool initClear = ma_splitter_node_init(graph, &clearCfg, nullptr, &impl_->worldClear) == MA_SUCCESS;
        const bool initMuffleLpf = initClear && ma_lpf_node_init(graph, &muffleLpfCfg, nullptr, &impl_->worldMuffled) == MA_SUCCESS;
        const bool initMuffleSp = initMuffleLpf && ma_splitter_node_init(graph, &muffleCfg, nullptr, &impl_->muffledSplitter) == MA_SUCCESS;
        const bool initRevM = initMuffleSp && initMeter(graph, impl_->reverbMeter);
        const bool initRev = initRevM && ma_reverb_node_init(graph, &revCfg, nullptr, &impl_->reverbNode) == MA_SUCCESS;

        if (initRev) {
            verblib_set_room_size(&impl_->reverbNode.reverb, 0.72f);
            verblib_set_damping(&impl_->reverbNode.reverb, 0.45f);
            verblib_set_width(&impl_->reverbNode.reverb, 0.85f);
            verblib_set_wet(&impl_->reverbNode.reverb, 1.0f);
            verblib_set_dry(&impl_->reverbNode.reverb, 0.0f);

            const bool wired =
                ma_node_attach_output_bus(&impl_->worldClear, 0, worldTarget, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&impl_->worldClear, 1, &impl_->reverbNode, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&impl_->worldMuffled, 0, &impl_->muffledSplitter, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&impl_->muffledSplitter, 0, worldTarget, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&impl_->muffledSplitter, 1, &impl_->reverbNode, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&impl_->reverbNode, 0, &impl_->reverbMeter.base, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&impl_->reverbMeter.base, 0, worldTarget, 0) == MA_SUCCESS;
            if (wired) {
                ma_node_set_output_bus_volume(&impl_->worldClear, 0, 1.0f);
                ma_node_set_output_bus_volume(&impl_->worldClear, 1, impl_->reverbAmount);
                ma_node_set_output_bus_volume(&impl_->muffledSplitter, 0, 1.0f);
                ma_node_set_output_bus_volume(&impl_->muffledSplitter, 1, std::max(impl_->reverbAmount, 0.28f));
                impl_->roomReady = true;
                impl_->reverbReady = true;
            }
        }
        if (!impl_->roomReady) {
            if (initRev) ma_reverb_node_uninit(&impl_->reverbNode, nullptr);
            if (initRevM) {
                ma_node_uninit(&impl_->reverbMeter.base, nullptr);
                impl_->reverbMeter.ready = false;
            }
            if (initMuffleSp) ma_splitter_node_uninit(&impl_->muffledSplitter, nullptr);
            if (initMuffleLpf) ma_lpf_node_uninit(&impl_->worldMuffled, nullptr);
            if (initClear) ma_splitter_node_uninit(&impl_->worldClear, nullptr);
        }
    }

    auto createVoice = [&](const SoundBuffer& buf, const SoundPlan& plan, ma_node* targetBus) -> std::unique_ptr<Voice> {
        auto voice = std::make_unique<Voice>();
        ma_audio_buffer_config bufCfg = ma_audio_buffer_config_init(
            ma_format_f32, static_cast<ma_uint32>(buf.channels), static_cast<ma_uint64>(buf.length()),
            buf.data.data(), nullptr);
        bufCfg.sampleRate = RATE;
        if (ma_audio_buffer_init(&bufCfg, &voice->buffer) != MA_SUCCESS) return nullptr;
        if (ma_sound_init_from_data_source(&impl_->engine, &voice->buffer, 0, nullptr, &voice->sound) != MA_SUCCESS) {
            ma_audio_buffer_uninit(&voice->buffer);
            return nullptr;
        }
        if (targetBus) ma_node_attach_output_bus(&voice->sound, 0, targetBus, 0);
        ma_sound_set_min_distance(&voice->sound, plan.minRange);
        ma_sound_set_max_distance(&voice->sound, 250.0f);
        voice->ready = true;
        return voice;
    };

    for (int k = 0; k < static_cast<int>(SoundId::COUNT); ++k) {
        const SoundPlan& plan = PLANS[k];
        SoundData& data = impl_->sounds[k];

        if (const SoundId src = suppressedSource(static_cast<SoundId>(k)); src != SoundId::COUNT) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(src)].variants) {
                if (!shot.data.empty()) data.variants.push_back(suppressShot(shot));
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotLmg) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::Shot)].variants) {
                if (!shot.data.empty()) data.variants.push_back(deepenLmg(shot));
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotDmr) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::Shot)].variants) {
                if (!shot.data.empty()) data.variants.push_back(shapeDmr(shot));
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotVal) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::Shot)].variants) {
                if (!shot.data.empty()) data.variants.push_back(shapeVal(shot));
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotRevolver) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotSniper)].variants) {
                if (!shot.data.empty()) {
                    data.variants.push_back(shapeShotVariant(shot, 1.08, 0.65, 115.0f, 0.30f, 1800.0f, 0.22f, 1.32f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotAa12) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotShotgun)].variants) {
                if (!shot.data.empty()) {
                    data.variants.push_back(shapeShotVariant(shot, 0.94, 0.52, 85.0f, 0.28f, 1200.0f, 0.14f, 1.28f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotP90) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotSmg)].variants) {
                if (!shot.data.empty()) {
                    data.variants.push_back(shapeShotVariant(shot, 1.14, 0.34, 155.0f, 0.14f, 2200.0f, 0.16f, 1.15f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotVector) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotSmg)].variants) {
                if (!shot.data.empty()) {
                    data.variants.push_back(shapeShotVariant(shot, 1.24, 0.26, 175.0f, 0.10f, 2550.0f, 0.14f, 1.12f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotScarH) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::Shot)].variants) {
                if (!shot.data.empty()) {
                    // Heavy 7.62x51mm NATO battle rifle: lower pitch, punchy 105 Hz chest thump & crisp 1500 Hz crack.
                    data.variants.push_back(shapeShotVariant(shot, 0.82, 0.62, 105.0f, 0.30f, 1500.0f, 0.18f, 1.28f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotBrowning725) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotShotgun)].variants) {
                if (!shot.data.empty()) {
                    // Browning 725 over-under 12ga: deeper chest boom (72 Hz) & crisp sporting crack (1400 Hz).
                    data.variants.push_back(shapeShotVariant(shot, 0.86, 0.68, 72.0f, 0.36f, 1400.0f, 0.16f, 1.34f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotKar98k) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotSniper)].variants) {
                if (!shot.data.empty()) {
                    // Kar98k 7.92x57mm Mauser: crisp supersonic crack (1850 Hz) & punchy 115 Hz wood-stock report.
                    data.variants.push_back(shapeShotVariant(shot, 1.12, 0.56, 115.0f, 0.28f, 1850.0f, 0.22f, 1.24f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotMk14Ebr) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotDmr)].variants) {
                if (!shot.data.empty()) {
                    // Mk 14 EBR 7.62x51mm NATO: metallic SAGE chassis snap (1780 Hz) & tight 112 Hz punch.
                    data.variants.push_back(shapeShotVariant(shot, 1.04, 0.58, 112.0f, 0.30f, 1780.0f, 0.22f, 1.26f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotFnFal) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotDmr)].variants) {
                if (!shot.data.empty()) {
                    // FN FAL 7.62x51mm NATO: deep resonant steel-receiver thump (94 Hz) & bark (1480 Hz).
                    data.variants.push_back(shapeShotVariant(shot, 0.88, 0.64, 94.0f, 0.34f, 1480.0f, 0.18f, 1.28f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotBarrettM82) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotSniper)].variants) {
                if (!shot.data.empty()) {
                    // Barrett M82A1 .50 BMG: massive 56 Hz anti-materiel cannon boom & dual-baffle brake blast (1280 Hz).
                    data.variants.push_back(shapeShotVariant(shot, 0.72, 0.78, 56.0f, 0.44f, 1280.0f, 0.20f, 1.42f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotPkpPecheneg) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotLmg)].variants) {
                if (!shot.data.empty()) {
                    // PKP Pecheneg 7.62x54mmR: heavy slow-cadence GPMG thud (84 Hz) & mechanical clack (1420 Hz).
                    data.variants.push_back(shapeShotVariant(shot, 0.84, 0.66, 84.0f, 0.36f, 1420.0f, 0.18f, 1.30f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::ShotMg4) {
            for (const SoundBuffer& shot : impl_->sounds[static_cast<int>(SoundId::ShotLmg)].variants) {
                if (!shot.data.empty()) {
                    // MG4 5.56mm NATO: fast crisp high-tempo belt-fed bark (126 Hz punch, 1950 Hz crack).
                    data.variants.push_back(shapeShotVariant(shot, 1.14, 0.54, 126.0f, 0.24f, 1950.0f, 0.22f, 1.20f));
                }
            }
        } else if (static_cast<SoundId>(k) == SoundId::BomberScream || static_cast<SoundId>(k) == SoundId::BomberCall) {
            // Optional custom voice recordings (e.g. bomber_scream.wav / bomber_scream_1.wav / .ogg):
            // if none are present, fall back silently to the synthesized version.
            if (!soundDir.empty()) {
                const char* base = static_cast<SoundId>(k) == SoundId::BomberScream ? "bomber_scream" : "bomber_call";
                for (const char* ext : {".wav", ".ogg"}) {
                    SoundBuffer b;
                    if (loadFile(soundDir + "/" + base + ext, &b)) {
                        data.variants.push_back(std::move(b));
                        ++s.filesLoaded;
                    }
                    for (int v = 1; v <= 8; ++v) {
                        SoundBuffer bv;
                        if (loadFile(soundDir + "/" + base + "_" + std::to_string(v) + ext, &bv)) {
                            data.variants.push_back(std::move(bv));
                            ++s.filesLoaded;
                        }
                    }
                }
            }
            if (data.variants.empty()) data.variants.push_back(generateSound(static_cast<SoundId>(k)));
        } else if (!plan.file) {
            data.variants.push_back(generateSound(static_cast<SoundId>(k)));
        } else if (!soundDir.empty()) {
            const int count = plan.variants > 0 ? plan.variants : 1;
            for (int v = 1; v <= count; ++v) {
                std::string path = soundDir + "/" + plan.file;
                if (plan.variants > 0) path += "_" + std::to_string(v);
                path += plan.ext;
                SoundBuffer buf;
                if (loadFile(path, &buf)) {
                    if (static_cast<SoundId>(k) == SoundId::HeadshotKill) boostHeadshotKill(buf);
                    data.variants.push_back(std::move(buf));
                    ++s.filesLoaded;
                } else {
                    if (s.filesMissing++ == 0) s.missingFile = path;
                }
            }
        } else {
            // No sound directory (pure test run): fall back to synthesized version if available.
            SoundBuffer fallback = generateSound(static_cast<SoundId>(k));
            if (!fallback.data.empty()) data.variants.push_back(std::move(fallback));
        }

        // Determine target bus for this sound group.
        const bool isWorld = plan.group == SoundGroup::Sfx;
        ma_node* clearTarget = nullptr;
        if (isWorld) {
            clearTarget = impl_->roomReady ? static_cast<ma_node*>(&impl_->worldClear) : worldTarget;
        } else if (impl_->groupsReady) {
            clearTarget = &impl_->groupMeters[static_cast<int>(plan.group)].base;
        } else {
            clearTarget = masterInput;
        }

        data.voices.resize(data.variants.size());
        data.nextVoice.assign(data.variants.size(), 0);
        if (isWorld && plan.spatialMuffle && impl_->roomReady) {
            data.muffledVoices.resize(data.variants.size());
            data.nextMuffledVoice.assign(data.variants.size(), 0);
        }

        for (std::size_t v = 0; v < data.variants.size(); ++v) {
            const SoundBuffer& buf = data.variants[v];
            if (buf.data.empty()) continue;
            for (int n = 0; n < plan.voices; ++n) {
                if (auto st = createVoice(buf, plan, clearTarget)) {
                    if (isWorld) ++s.voicesClear;
                    else ++s.voicesDirect;
                    data.voices[v].push_back(std::move(st));
                }
            }
            if (!data.muffledVoices.empty()) {
                const int muffleCount = std::max(2, (plan.voices + 1) / 2);
                for (int n = 0; n < muffleCount; ++n) {
                    if (auto st = createVoice(buf, plan, &impl_->worldMuffled)) {
                        ++s.voicesMuffled;
                        data.muffledVoices[v].push_back(std::move(st));
                    }
                }
            }
        }
    }

    // 5. Ambient loops (wind, industrial, hall), menu/workbench music, and Boss/Overdrive combat music.
    ma_node* musicTarget = impl_->groupsReady
                               ? static_cast<ma_node*>(&impl_->groupMeters[static_cast<int>(SoundGroup::Music)].base)
                               : masterInput;
    if (!soundDir.empty()) {
        auto loadStream = [&](Impl::LoopStream& stream, const char* file, ma_node* targetBus, float base,
                              bool optional = false) -> bool {
            const std::string path = soundDir + "/" + file;
            if (optional) {
                std::error_code ec;
                if (!std::filesystem::is_regular_file(path, ec)) return false;
            }
            const ma_uint32 flags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;
            if (ma_sound_init_from_file(&impl_->engine, path.c_str(), flags, nullptr, nullptr, &stream.sound) != MA_SUCCESS) {
                if (!optional && s.filesMissing++ == 0) s.missingFile = path;
                return false;
            }
            if (targetBus) ma_node_attach_output_bus(&stream.sound, 0, targetBus, 0);
            ma_sound_set_looping(&stream.sound, MA_TRUE);
            ma_sound_set_volume(&stream.sound, 0.0f);
            stream.baseVolume = base;
            stream.ready = true;
            ++s.filesLoaded;
            return true;
        };
        const char* ambientFiles[3] = {"ambience_wind.ogg", "ambience_industrial.ogg", "ambience_hall.ogg"};
        int ambientOk = 0;
        for (int i = 0; i < 3; ++i) {
            if (loadStream(impl_->ambient[i], ambientFiles[i], worldTarget, 0.28f)) ++ambientOk;
        }
        impl_->ambientReady = ambientOk == 3;
        impl_->musicReady = loadStream(impl_->music, "music_menu.ogg", musicTarget, 0.50f);
        loadStream(impl_->overdriveMusicStream, "music_overdrive.ogg", musicTarget, 0.86f, true);
        loadStream(impl_->bossMusic, "music_boss.ogg", musicTarget, 0.95f, true);
    }
    if (!impl_->overdriveMusicStream.ready) {
        Impl::BufferLoop& om = impl_->overdriveMusic;
        om.pcm = generateOverdriveMusicLoop();
        if (!om.pcm.data.empty()) {
            ma_audio_buffer_config bufCfg = ma_audio_buffer_config_init(
                ma_format_f32, static_cast<ma_uint32>(om.pcm.channels), static_cast<ma_uint64>(om.pcm.length()),
                om.pcm.data.data(), nullptr);
            bufCfg.sampleRate = RATE;
            if (ma_audio_buffer_init(&bufCfg, &om.buffer) == MA_SUCCESS) {
                if (ma_sound_init_from_data_source(&impl_->engine, &om.buffer, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr,
                                                   &om.sound) == MA_SUCCESS) {
                    if (musicTarget) ma_node_attach_output_bus(&om.sound, 0, musicTarget, 0);
                    ma_sound_set_looping(&om.sound, MA_TRUE);
                    ma_sound_set_volume(&om.sound, 0.0f);
                    om.ready = true;
                } else {
                    ma_audio_buffer_uninit(&om.buffer);
                }
            }
        }
    }

    s.running = true;
    s.muffleReady = impl_->healthReady;
    s.reverbReady = impl_->reverbReady;
    s.limiterReady = impl_->limiterReady;
    s.ambientReady = impl_->ambientReady;
    s.musicReady = impl_->musicReady;
    s.overdriveMusicReady = impl_->overdriveMusicStream.ready || impl_->overdriveMusic.ready;
    s.bossMusicReady = impl_->bossMusic.ready;
    s.reverbAmount = impl_->reverbAmount;
    ma_device* dev = ma_engine_get_device(&impl_->engine);
    if (dev) {
        char name[MA_MAX_DEVICE_NAME_LENGTH + 1] = {};
        if (ma_device_get_name(dev, ma_device_type_playback, name, sizeof name, nullptr) == MA_SUCCESS) {
            s.device = name;
        }
        s.sampleRate = static_cast<int>(dev->playback.internalSampleRate);
        if (dev->playback.internalSampleRate > 0) {
            s.bufferMs = 1000.0 * dev->playback.internalPeriodSizeInFrames / dev->playback.internalSampleRate;
        }
    }
    return true;
}

void Audio::shutdown() {
    if (!impl_) return;
    // 1. Tear down all sounds first
    auto clearVoices = [](std::vector<std::vector<std::unique_ptr<Voice>>>& list) {
        for (auto& variant : list) {
            for (auto& voice : variant) {
                if (!voice->ready) continue;
                ma_sound_uninit(&voice->sound);
                ma_audio_buffer_uninit(&voice->buffer);
            }
        }
        list.clear();
    };
    for (SoundData& data : impl_->sounds) {
        clearVoices(data.voices);
        clearVoices(data.muffledVoices);
    }
    for (int i = 0; i < 3; ++i) {
        if (impl_->ambient[i].ready) {
            ma_sound_uninit(&impl_->ambient[i].sound);
            impl_->ambient[i].ready = false;
        }
    }
    if (impl_->music.ready) {
        ma_sound_uninit(&impl_->music.sound);
        impl_->music.ready = false;
    }
    if (impl_->overdriveMusicStream.ready) {
        ma_sound_uninit(&impl_->overdriveMusicStream.sound);
        impl_->overdriveMusicStream.ready = false;
    }
    if (impl_->bossMusic.ready) {
        ma_sound_uninit(&impl_->bossMusic.sound);
        impl_->bossMusic.ready = false;
    }
    if (impl_->overdriveMusic.ready) {
        ma_sound_uninit(&impl_->overdriveMusic.sound);
        ma_audio_buffer_uninit(&impl_->overdriveMusic.buffer);
        impl_->overdriveMusic.ready = false;
    }
    // 2. Then uninit all graph nodes in reverse order
    if (impl_->roomReady) {
        ma_reverb_node_uninit(&impl_->reverbNode, nullptr);
        if (impl_->reverbMeter.ready) ma_node_uninit(&impl_->reverbMeter.base, nullptr);
        ma_splitter_node_uninit(&impl_->muffledSplitter, nullptr);
        ma_lpf_node_uninit(&impl_->worldMuffled, nullptr);
        ma_splitter_node_uninit(&impl_->worldClear, nullptr);
        impl_->roomReady = false;
        impl_->reverbReady = false;
    }
    if (impl_->healthReady) {
        ma_lpf_node_uninit(&impl_->healthLpf, nullptr);
        ma_splitter_node_uninit(&impl_->healthSplitter, nullptr);
        impl_->healthReady = false;
    }
    for (int g = 0; g < static_cast<int>(SoundGroup::COUNT); ++g) {
        if (impl_->groupMeters[g].ready) ma_node_uninit(&impl_->groupMeters[g].base, nullptr);
    }
    if (impl_->limiter.ready) ma_node_uninit(&impl_->limiter.base, nullptr);
    // 3. Finally engine and optional context
    if (impl_->engineReady) ma_engine_uninit(&impl_->engine);
    if (impl_->contextReady) ma_context_uninit(&impl_->context);
    delete impl_;
    impl_ = nullptr;
}

bool Audio::switchDevice(const std::string& deviceName, std::string* error) {
    if (!impl_) return start("assets/sounds", error, deviceName);
    const std::string dir = impl_->soundDir;
    const float vol = impl_->volume;
    const bool muted = impl_->muted;
    const float g0 = impl_->groups[0], g1 = impl_->groups[1], g2 = impl_->groups[2], g3 = impl_->groups[3];
    const float rev = impl_->reverbAmount;
    const bool music = impl_->musicActive;
    const bool odMusic = impl_->overdriveMusicActive;
    const bool odIntense = impl_->overdriveMusicIntense;
    const bool bMusic = impl_->bossMusicActive;
    const bool bFinal = impl_->bossMusicFinal;
    const float a0 = impl_->ambient[0].target, a1 = impl_->ambient[1].target, a2 = impl_->ambient[2].target;
    if (!start(dir, error, deviceName)) return false;
    setVolume(vol);
    setMuted(muted);
    setGroupVolumes(g0, g1, g2, g3);
    setReverb(rev);
    setAmbient(a0, a1, a2);
    setMusic(music);
    setOverdriveMusic(odMusic, odIntense);
    setBossMusic(bMusic, bFinal);
    return true;
}

void Audio::setListener(Vec3 pos, Vec3 look) {
    if (!impl_) return;
    impl_->listenerPos = pos;
    ma_engine_listener_set_position(&impl_->engine, 0, pos.x, pos.y, pos.z);
    ma_engine_listener_set_direction(&impl_->engine, 0, look.x, look.y, look.z);
    ma_engine_listener_set_world_up(&impl_->engine, 0, 0.0f, 1.0f, 0.0f);
}

void Audio::setVolume(float volume) {
    if (!impl_) return;
    impl_->volume = std::clamp(volume, 0.0f, 1.0f);
    ma_engine_set_volume(&impl_->engine, impl_->muted ? 0.0f : impl_->volume);
}

void Audio::setMuted(bool muted) {
    if (!impl_) return;
    if (impl_->muted == muted) return;
    impl_->muted = muted;
    ma_engine_set_volume(&impl_->engine, impl_->muted ? 0.0f : impl_->volume);
}

void Audio::setGroupVolumes(float sfx, float hits, float music, float menu) {
    if (!impl_) return;
    impl_->groups[0] = std::clamp(sfx, 0.0f, 1.0f);
    impl_->groups[1] = std::clamp(hits, 0.0f, 1.0f);
    impl_->groups[2] = std::clamp(music, 0.0f, 1.0f);
    impl_->groups[3] = std::clamp(menu, 0.0f, 1.0f);
    if (!impl_->groupsReady) return;
    impl_->groupMeters[static_cast<int>(SoundGroup::Sfx)].targetVolume.store(impl_->groups[0],
                                                                              std::memory_order_relaxed);
    impl_->groupMeters[static_cast<int>(SoundGroup::Hits)].targetVolume.store(impl_->groups[1],
                                                                               std::memory_order_relaxed);
    impl_->groupMeters[static_cast<int>(SoundGroup::Music)].targetVolume.store(impl_->groups[2],
                                                                                std::memory_order_relaxed);
    impl_->groupMeters[static_cast<int>(SoundGroup::Menu)].targetVolume.store(impl_->groups[3],
                                                                               std::memory_order_relaxed);
}

float streakPitch(int kills) {
    // Musical escalation across all 15 tiers: consonant intervals early (0, +2, +4, +5, +7 st),
    // then controlled half/micro-step lift through Godlike and Mythic capped cleanly at +10 st (~1.78x)
    // so rapid high-tier chains stay bright and exciting without shrill squeaking.
    float semitones = 0.0f;
    if (kills <= 2) semitones = 0.0f;        // Double Kill (1.000x)
    else if (kills == 3) semitones = 2.0f;   // Triple Kill (1.122x, M2)
    else if (kills == 4) semitones = 4.0f;   // Quad Kill (1.260x, M3)
    else if (kills == 5) semitones = 5.0f;   // Rampage (1.335x, P4)
    else if (kills == 6) semitones = 7.0f;   // Unstoppable (1.498x, P5 + Mid stinger)
    else if (kills == 7) semitones = 7.5f;   // Dominating (1.542x)
    else if (kills == 8) semitones = 8.0f;   // Mega Kill (1.587x)
    else if (kills == 9) semitones = 8.5f;   // Ultra Kill (1.634x)
    else if (kills == 10) semitones = 9.0f;  // Monster Kill (1.682x, M6 + High stinger)
    else if (kills == 11) semitones = 9.25f; // Ludicrous (1.706x)
    else if (kills == 12) semitones = 9.50f; // Godlike (1.731x)
    else if (kills <= 14) semitones = 9.65f; // Beyond Godlike (1.746x)
    else if (kills <= 19) semitones = 9.80f; // Extinction (1.761x + Mythic stinger)
    else if (kills <= 24) semitones = 9.90f; // Apocalypse (1.772x)
    else semitones = 10.0f;                  // Ascended 25+ (1.782x cap)
    return std::pow(2.0f, semitones / 12.0f);
}

SoundId streakLayerSound(int kills) {
    if (kills >= 15) return SoundId::StreakTierMythic;
    if (kills >= 10) return SoundId::StreakTierHigh;
    if (kills >= 6) return SoundId::StreakTierMid;
    return SoundId::COUNT;
}

void Audio::setMuffle(float amount) {
    if (!impl_ || !impl_->healthReady) return;
    const float m = std::clamp(amount, 0.0f, 1.0f);
    ma_node_set_output_bus_volume(&impl_->healthSplitter, 0, 1.0f - 0.65f * m);
    ma_node_set_output_bus_volume(&impl_->healthSplitter, 1, 0.65f * m);
}

void Audio::setReverb(float amount) {
    if (!impl_) return;
    impl_->reverbAmount = std::clamp(amount, 0.0f, 1.0f);
    impl_->status.reverbAmount = impl_->reverbAmount;
    if (!impl_->roomReady) return;
    ma_node_set_output_bus_volume(&impl_->worldClear, 1, impl_->reverbAmount);
    // Occluded and distant sounds always get subtle room reverb (unless reverb is 0).
    const float muffleRev = impl_->reverbAmount > 0.001f ? std::max(impl_->reverbAmount, 0.28f) : 0.0f;
    ma_node_set_output_bus_volume(&impl_->muffledSplitter, 1, muffleRev);
}

void Audio::setAmbient(float wind, float industrial, float hall) {
    if (!impl_) return;
    impl_->ambient[0].target = std::clamp(wind, 0.0f, 1.0f);
    impl_->ambient[1].target = std::clamp(industrial, 0.0f, 1.0f);
    impl_->ambient[2].target = std::clamp(hall, 0.0f, 1.0f);
}

void Audio::setMusic(bool active) {
    if (!impl_) return;
    impl_->musicActive = active;
    impl_->music.target = active ? 1.0f : 0.0f;
}

void Audio::setOverdriveMusic(bool active, bool intense) {
    if (!impl_) return;
    impl_->overdriveMusicActive = active;
    impl_->overdriveMusicIntense = intense;
    impl_->overdriveMusicStream.target = active ? (intense ? 1.0f : 0.92f) : 0.0f;
    impl_->overdriveMusic.target = active ? (intense ? 1.0f : 0.90f) : 0.0f;
    impl_->overdriveMusic.targetPitch = intense ? 1.06f : 1.00f;
}

void Audio::setBossMusic(bool active, bool finalBoss) {
    if (!impl_) return;
    impl_->bossMusicActive = active;
    impl_->bossMusicFinal = finalBoss;
    impl_->bossMusic.target = active ? (finalBoss ? 1.0f : 0.94f) : 0.0f;
}

void Audio::triggerDuck(float durationSec, float sfxFactor, bool includeMusic, float delaySec) {
    if (!impl_) return;
    const float dur = std::max(durationSec, 0.0f);
    const float fac = std::clamp(sfxFactor, 0.15f, 1.0f);
    const float delay = std::max(delaySec, 0.0f);
    if (dur <= 0.0f) return;
    if (delay <= impl_->duckDelay || impl_->duckRem <= 0.0f) {
        impl_->duckDelay = delay;
        impl_->duckRem = dur;
        impl_->duckLevel = fac;
    }
    if (delay <= 0.0f && impl_->groupsReady) {
        impl_->groupMeters[static_cast<int>(SoundGroup::Sfx)].duckFactor.store(fac, std::memory_order_relaxed);
    }
    if (includeMusic) {
        impl_->musicDuckDelay = delay;
        impl_->musicDuckRem = dur;
        impl_->musicDuckLevel = fac;
        if (delay <= 0.0f && impl_->groupsReady) {
            impl_->groupMeters[static_cast<int>(SoundGroup::Music)].duckFactor.store(fac, std::memory_order_relaxed);
        }
    }
}

void Audio::triggerSilence(float durationSec) {
    if (!impl_) return;
    impl_->silenceRem = std::max(impl_->silenceRem, durationSec);
}

void Audio::update(float deltaSec) {
    if (!impl_) return;
    const float dt = std::clamp(deltaSec, 0.0f, 0.1f);
    if (impl_->silenceRem > 0.0f) {
        impl_->silenceRem = std::max(0.0f, impl_->silenceRem - dt);
    }
    const bool silenced = impl_->silenceRem > 0.0f;

    // Smoothly release brief Sfx/Music ducking so alarms and klaxons cut cleanly through combat.
    if (impl_->duckDelay > 0.0f) {
        impl_->duckDelay = std::max(0.0f, impl_->duckDelay - dt);
        if (impl_->duckDelay <= 0.0f && impl_->duckRem > 0.0f && impl_->groupsReady) {
            impl_->groupMeters[static_cast<int>(SoundGroup::Sfx)].duckFactor.store(impl_->duckLevel,
                                                                                   std::memory_order_relaxed);
        }
    } else if (impl_->duckRem > 0.0f) {
        impl_->duckRem = std::max(0.0f, impl_->duckRem - dt);
        if (impl_->groupsReady) {
            const float duck = impl_->duckRem > 0.0f ? impl_->duckLevel : 1.0f;
            impl_->groupMeters[static_cast<int>(SoundGroup::Sfx)].duckFactor.store(duck, std::memory_order_relaxed);
        }
    }
    if (impl_->musicDuckDelay > 0.0f) {
        impl_->musicDuckDelay = std::max(0.0f, impl_->musicDuckDelay - dt);
        if (impl_->musicDuckDelay <= 0.0f && impl_->musicDuckRem > 0.0f && impl_->groupsReady) {
            impl_->groupMeters[static_cast<int>(SoundGroup::Music)].duckFactor.store(impl_->musicDuckLevel,
                                                                                     std::memory_order_relaxed);
        }
    } else if (impl_->musicDuckRem > 0.0f) {
        impl_->musicDuckRem = std::max(0.0f, impl_->musicDuckRem - dt);
        if (impl_->groupsReady) {
            const float duck = impl_->musicDuckRem > 0.0f ? impl_->musicDuckLevel : 1.0f;
            impl_->groupMeters[static_cast<int>(SoundGroup::Music)].duckFactor.store(duck, std::memory_order_relaxed);
        }
    }

    // Crossfade ambient loops smoothly (suppressed sharply during Overdrive silence cue).
    for (int i = 0; i < 3; ++i) {
        Impl::LoopStream& st = impl_->ambient[i];
        if (!st.ready) continue;
        const float effTarget = silenced ? 0.0f : st.target;
        const float ambRate = silenced ? 18.0f : 2.5f;
        st.level += (effTarget - st.level) * std::min(1.0f, dt * ambRate);
        if (effTarget > 0.002f && !st.playing) {
            ma_sound_start(&st.sound);
            st.playing = true;
        }
        if (st.playing) {
            ma_sound_set_volume(&st.sound, st.level * st.baseVolume);
            if (effTarget <= 0.002f && st.level < 0.003f) {
                st.level = 0.0f;
                ma_sound_set_volume(&st.sound, 0.0f);
                ma_sound_stop(&st.sound);
                st.playing = false;
            }
        }
    }
    // Fade menu/workbench music in and out smoothly (always off in combat).
    if (impl_->music.ready) {
        Impl::LoopStream& st = impl_->music;
        const float rate = st.target > st.level ? 1.8f : 2.8f;
        st.level += (st.target - st.level) * std::min(1.0f, dt * rate);
        if (st.target > 0.002f && !st.playing) {
            ma_sound_start(&st.sound);
            st.playing = true;
        }
        if (st.playing) {
            ma_sound_set_volume(&st.sound, st.level * st.baseVolume);
            if (st.target <= 0.002f && st.level < 0.003f) {
                st.level = 0.0f;
                ma_sound_set_volume(&st.sound, 0.0f);
                ma_sound_stop(&st.sound);
                st.playing = false;
            }
        }
    }
    // Fade streamed combat music (Overdrive / Boss) cleanly, respecting pre-alarm silence cues.
    auto updateCombatStream = [&](Impl::LoopStream& st) {
        if (!st.ready) return;
        const float effTarget = silenced ? 0.0f : st.target;
        const float rate = silenced ? 20.0f : (effTarget > st.level ? 1.6f : 2.8f);
        st.level += (effTarget - st.level) * std::min(1.0f, dt * rate);
        if (effTarget > 0.002f && !st.playing) {
            ma_sound_start(&st.sound);
            st.playing = true;
        }
        if (st.playing) {
            ma_sound_set_volume(&st.sound, st.level * st.baseVolume);
            if (effTarget <= 0.002f && st.level < 0.003f) {
                st.level = 0.0f;
                ma_sound_set_volume(&st.sound, 0.0f);
                ma_sound_stop(&st.sound);
                st.playing = false;
            }
        }
    };
    updateCombatStream(impl_->overdriveMusicStream);
    updateCombatStream(impl_->bossMusic);
    // Fade procedural Overdrive combat synth music cleanly (fallback when music_overdrive.ogg is absent).
    if (impl_->overdriveMusic.ready) {
        Impl::BufferLoop& om = impl_->overdriveMusic;
        const float effTarget = silenced ? 0.0f : om.target;
        const float rate = silenced ? 20.0f : (effTarget > om.level ? 1.6f : 2.8f);
        om.level += (effTarget - om.level) * std::min(1.0f, dt * rate);
        om.pitch += (om.targetPitch - om.pitch) * std::min(1.0f, dt * 3.0f);
        if (effTarget > 0.002f && !om.playing) {
            ma_sound_start(&om.sound);
            om.playing = true;
        }
        if (om.playing) {
            ma_sound_set_volume(&om.sound, om.level * om.baseVolume);
            ma_sound_set_pitch(&om.sound, om.pitch);
            if (effTarget <= 0.002f && om.level < 0.003f) {
                om.level = 0.0f;
                ma_sound_set_volume(&om.sound, 0.0f);
                ma_sound_stop(&om.sound);
                om.playing = false;
            }
        }
    }
    // Smoothly decay live output level for sound test.
    const float old = impl_->limiter.currentLevel.load(std::memory_order_relaxed);
    impl_->limiter.currentLevel.store(old * std::exp(-dt * 6.0f), std::memory_order_relaxed);
}

void Audio::resetMeters() {
    if (!impl_) return;
    impl_->limiter.reset();
    impl_->reverbMeter.reset();
    for (int g = 0; g < static_cast<int>(SoundGroup::COUNT); ++g) impl_->groupMeters[g].reset();
    impl_->status.soundsOccluded = 0;
    impl_->status.soundsDistant = 0;
}

void Audio::play(SoundId sound, const Vec3* pos, float volume, float pitch, float delay, bool occluded, float pan) {
    if (!impl_) return;
    const int k = static_cast<int>(sound);
    SoundData& data = impl_->sounds[k];
    if (data.voices.empty()) return;

    if (isHighPriority(sound)) {
        const bool strongDuck = sound == SoundId::Kill || sound == SoundId::HeadshotKill || sound == SoundId::ArmorBreak ||
                                sound == SoundId::StreakTierHigh || sound == SoundId::StreakTierMythic;
        const float wantDur = strongDuck ? 0.26f : 0.20f;
        const float wantLevel = strongDuck ? 0.68f : 0.78f;
        if (impl_->duckDelay <= 0.0f && impl_->duckRem < wantDur) {
            impl_->duckRem = wantDur;
            impl_->duckLevel = wantLevel;
            if (impl_->groupsReady) {
                impl_->groupMeters[static_cast<int>(SoundGroup::Sfx)].duckFactor.store(wantLevel,
                                                                                       std::memory_order_relaxed);
            }
        }
    }

    const float dist = pos ? length(*pos - impl_->listenerPos) : 0.0f;
    const bool distant = pos && dist > DISTANT_RANGE;
    const bool useMuffled = pos && (occluded || distant) && !data.muffledVoices.empty();
    if (occluded && pos) ++impl_->status.soundsOccluded;
    if (distant) ++impl_->status.soundsDistant;

    const std::size_t v = data.nextVariant++ % data.voices.size();
    auto& pool = useMuffled ? data.muffledVoices[v] : data.voices[v];
    if (pool.empty()) return;
    auto& cursor = useMuffled ? data.nextMuffledVoice[v] : data.nextVoice[v];
    const std::size_t n = cursor++ % pool.size();
    Voice& voice = *pool[n];

    if (sound == SoundId::TestTone && voice.testToneRan && ma_sound_at_end(&voice.sound)) ++impl_->status.tonesFinished;
    ma_sound_stop(&voice.sound);
    ma_sound_seek_to_pcm_frame(&voice.sound, 0);
    // Quieter behind a wall (56%); at distance, 3D attenuation handles the rest.
    const float occludedFactor = (occluded && pos) ? 0.56f : 1.0f;
    ma_sound_set_volume(&voice.sound, PLANS[k].volume * volume * occludedFactor);
    ma_sound_set_pitch(&voice.sound, pitch);
    if (pos) {
        ma_sound_set_spatialization_enabled(&voice.sound, MA_TRUE);
        ma_sound_set_position(&voice.sound, pos->x, pos->y, pos->z);
        ma_sound_set_pan(&voice.sound, 0.0f);
    } else {
        ma_sound_set_spatialization_enabled(&voice.sound, MA_FALSE);
        ma_sound_set_pan(&voice.sound, std::clamp(pan, -1.0f, 1.0f));
    }
    const ma_uint64 now = ma_engine_get_time_in_pcm_frames(&impl_->engine);
    const ma_uint64 startFrame = now + static_cast<ma_uint64>((delay > 0.0f ? delay : 0.0f) * RATE);
    ma_sound_set_start_time_in_pcm_frames(&voice.sound, startFrame);
    ma_sound_set_stop_time_in_pcm_frames(&voice.sound, ~static_cast<ma_uint64>(0));
    if (ma_sound_start(&voice.sound) == MA_SUCCESS) {
        ++impl_->status.soundsStarted;
        if (sound == SoundId::TestTone) {
            voice.testToneRan = true;
            ++impl_->status.tonesStarted;
        }
    }
}

void Audio::stop(SoundId sound) {
    if (!impl_) return;
    const int k = static_cast<int>(sound);
    if (k < 0 || k >= static_cast<int>(SoundId::COUNT)) return;
    SoundData& data = impl_->sounds[k];
    for (auto& variant : data.voices) {
        for (auto& voice : variant) {
            if (!voice || !voice->ready) continue;
            ma_sound_stop(&voice->sound);
            ma_sound_seek_to_pcm_frame(&voice->sound, 0);
        }
    }
    for (auto& variant : data.muffledVoices) {
        for (auto& voice : variant) {
            if (!voice || !voice->ready) continue;
            ma_sound_stop(&voice->sound);
            ma_sound_seek_to_pcm_frame(&voice->sound, 0);
        }
    }
}

int Audio::writeGeneratedSounds(const std::string& dir) {
    // 16-bit mono, 48 kHz (writes the 10 legacy reference tones).
    auto writeWav = [&](const std::string& name, const SoundBuffer& buf, double pitch) {
        if (buf.data.empty()) return 0;
        std::vector<short> samples;
        const double len = static_cast<double>(buf.data.size()) / pitch;
        for (std::size_t i = 0; i < static_cast<std::size_t>(len); ++i) {
            const double q = static_cast<double>(i) * pitch;
            const std::size_t j = static_cast<std::size_t>(q);
            const double f = q - static_cast<double>(j);
            const double x0 = buf.data[std::min(j, buf.data.size() - 1)], x1 = buf.data[std::min(j + 1, buf.data.size() - 1)];
            const double x = std::clamp(x0 + (x1 - x0) * f, -1.0, 1.0);
            samples.push_back(static_cast<short>(std::lround(x * 32767.0)));
        }
        std::FILE* file = std::fopen((dir + "/" + name + ".wav").c_str(), "wb");
        if (!file) return 0;
        const std::uint32_t dataBytes = static_cast<std::uint32_t>(samples.size() * 2), rate = RATE, byteRate = RATE * 2;
        const std::uint32_t riff = 36 + dataBytes, fmt = 16;
        const std::uint16_t pcm = 1, ch = 1, block = 2, bits = 16;
        std::fwrite("RIFF", 1, 4, file);
        std::fwrite(&riff, 4, 1, file);
        std::fwrite("WAVEfmt ", 1, 8, file);
        std::fwrite(&fmt, 4, 1, file);
        std::fwrite(&pcm, 2, 1, file);
        std::fwrite(&ch, 2, 1, file);
        std::fwrite(&rate, 4, 1, file);
        std::fwrite(&byteRate, 4, 1, file);
        std::fwrite(&block, 2, 1, file);
        std::fwrite(&bits, 2, 1, file);
        std::fwrite("data", 1, 4, file);
        std::fwrite(&dataBytes, 4, 1, file);
        std::fwrite(samples.data(), 2, samples.size(), file);
        std::fclose(file);
        return 1;
    };
    int count = 0;
    count += writeWav("kill", generateSound(SoundId::LegacyKill), 1.0);
    count += writeWav("kopfschuss_treffer", generateSound(SoundId::LegacyHeadshot), 1.0);
    count += writeWav("kopfschuss_kill", generateSound(SoundId::LegacyHeadshotKill), 1.0);
    for (int kills = 2; kills <= 12; ++kills) {
        count += writeWav("streak_" + std::to_string(kills), generateSound(SoundId::LegacyStreak), streakPitch(kills));
    }
    count += writeWav("streak_15", generateSound(SoundId::LegacyStreak), streakPitch(15));
    count += writeWav("streak_25", generateSound(SoundId::LegacyStreak), streakPitch(25));
    count += writeWav("streak_tier_mid", generateSound(SoundId::StreakTierMid), 1.0);
    count += writeWav("streak_tier_high", generateSound(SoundId::StreakTierHigh), 1.0);
    count += writeWav("streak_tier_mythic", generateSound(SoundId::StreakTierMythic), 1.0);
    count += writeWav("medal", generateSound(SoundId::LegacyMedal), 1.0);
    count += writeWav("herzschlag", generateSound(SoundId::LegacyHeartbeat), 1.0);
    return count;
}

AudioStatus Audio::status() {
    if (!impl_) return AudioStatus{};
    for (auto& variant : impl_->sounds[static_cast<int>(SoundId::TestTone)].voices) {
        for (auto& voice : variant) {
            if (voice->testToneRan && ma_sound_at_end(&voice->sound)) {
                voice->testToneRan = false;
                ++impl_->status.tonesFinished;
            }
        }
    }
    impl_->status.reverbAmount = impl_->reverbAmount;
    impl_->status.reverbRmsDb = impl_->reverbMeter.rmsDb();
    impl_->status.peakPreLimiter = impl_->limiter.peakPre.load(std::memory_order_relaxed);
    impl_->status.peakPostLimiter = impl_->limiter.peakPost.load(std::memory_order_relaxed);
    impl_->status.currentLevel = impl_->limiter.currentLevel.load(std::memory_order_relaxed);
    impl_->status.limiterEngagements = impl_->limiter.engagements.load(std::memory_order_relaxed);
    for (int g = 0; g < static_cast<int>(SoundGroup::COUNT); ++g) {
        impl_->status.groupRmsDb[g] = impl_->groupMeters[g].rmsDb();
    }
    impl_->status.ambientReady = impl_->ambientReady;
    impl_->status.musicReady = impl_->musicReady;
    for (int i = 0; i < 3; ++i) impl_->status.ambientLevels[i] = impl_->ambient[i].level;
    impl_->status.musicActive = impl_->musicActive;
    impl_->status.overdriveMusicReady = impl_->overdriveMusicStream.ready || impl_->overdriveMusic.ready;
    impl_->status.overdriveMusicActive = impl_->overdriveMusicActive;
    impl_->status.bossMusicReady = impl_->bossMusic.ready;
    impl_->status.bossMusicActive = impl_->bossMusicActive;
    return impl_->status;
}

} // namespace milly
