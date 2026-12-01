#include "client/audio.h"
#include "client/audio_synth.h"

// miniaudio besteht aus einer einzigen Datei. Genau hier wird sie eingebaut,
// zusammen mit stb_vorbis für OGG-Dateien und ma_reverb_node/verblib für Hall (M5c).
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
#include <memory>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr int RATE = TON_RATE;
constexpr ma_uint32 KANAELE = 2;
constexpr float FERN_ABSTAND = 28.0f; // ab hier klingen 3D-Klänge dumpfer und mit mehr Hall

// Atomare Hilfsfunktion für Maximum von positiven Floats (lock-free, ASan-sicher).
void atomarMax(std::atomic<float>& ziel, float wert) {
    float alt = ziel.load(std::memory_order_relaxed);
    while (wert > alt && !ziel.compare_exchange_weak(alt, wert, std::memory_order_relaxed)) {}
}

// --- Eigener Knoten 1: Gruppen-Lautstärke + RMS-Lautheits-Messer (M5c, Schritt 11) ---
struct MesserNode {
    ma_node_base basis{};
    ma_uint32 kanaele = KANAELE;
    std::atomic<float> zielLautstaerke{1.0f};
    std::atomic<float> duckFaktor{1.0f};
    float aktuelleLautstaerke = 1.0f;
    // Feste Skalierung (1e6) für lock-free Energie-Summe aktiver Samples (> -60 dBFS).
    std::atomic<std::uint64_t> energieSumme{0};
    std::atomic<std::uint64_t> aktiveSamples{0};
    std::atomic<float> spitze{0.0f};
    bool bereit = false;

    void zuruecksetzen() {
        energieSumme.store(0, std::memory_order_relaxed);
        aktiveSamples.store(0, std::memory_order_relaxed);
        spitze.store(0.0f, std::memory_order_relaxed);
    }

    float rmsDb() const {
        const std::uint64_t n = aktiveSamples.load(std::memory_order_relaxed);
        if (n == 0) return -100.0f;
        const double mittel = static_cast<double>(energieSumme.load(std::memory_order_relaxed)) / (1.0e6 * static_cast<double>(n));
        if (mittel <= 1.0e-12) return -100.0f;
        return static_cast<float>(10.0 * std::log10(mittel));
    }
};

void messerVerarbeite(ma_node* pNode, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut,
                      ma_uint32* pFrameCountOut) {
    (void)pFrameCountIn;
    auto* m = reinterpret_cast<MesserNode*>(pNode);
    const ma_uint32 frames = *pFrameCountOut;
    const ma_uint32 ch = m->kanaele;
    const float* in = (ppFramesIn && ppFramesIn[0]) ? ppFramesIn[0] : nullptr;
    float* out = ppFramesOut[0];
    if (!in) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * ch * sizeof(float));
        return;
    }

    const float ziel = m->zielLautstaerke.load(std::memory_order_relaxed) * m->duckFaktor.load(std::memory_order_relaxed);
    float gain = m->aktuelleLautstaerke;
    constexpr float GLAETTUNG = 0.004f; // weiches Nachführen (~5 ms, kein Knacken)
    float blockSpitze = 0.0f;
    std::uint64_t blockEnergie = 0;
    std::uint64_t blockAktiv = 0;

    for (ma_uint32 i = 0; i < frames; ++i) {
        gain += (ziel - gain) * GLAETTUNG;
        for (ma_uint32 c = 0; c < ch; ++c) {
            const float x = in[i * ch + c] * gain;
            out[i * ch + c] = x;
            const float ax = std::fabs(x);
            if (ax > blockSpitze) blockSpitze = ax;
            if (ax > 0.001f) { // > -60 dBFS
                const float clamped = ax > 4.0f ? 4.0f : ax;
                blockEnergie += static_cast<std::uint64_t>(clamped * clamped * 1.0e6f);
                ++blockAktiv;
            }
        }
    }
    m->aktuelleLautstaerke = gain;
    if (blockSpitze > 0.0f) atomarMax(m->spitze, blockSpitze);
    if (blockAktiv > 0) {
        m->energieSumme.fetch_add(blockEnergie, std::memory_order_relaxed);
        m->aktiveSamples.fetch_add(blockAktiv, std::memory_order_relaxed);
    }
}

ma_node_vtable MESSER_VTABLE = {
    messerVerarbeite,
    nullptr,
    1,
    1,
    0,
};

bool initMesser(ma_node_graph* graph, MesserNode& m) {
    ma_node_config cfg = ma_node_config_init();
    cfg.vtable = &MESSER_VTABLE;
    cfg.pInputChannels = &m.kanaele;
    cfg.pOutputChannels = &m.kanaele;
    if (ma_node_init(graph, &cfg, nullptr, &m.basis) != MA_SUCCESS) return false;
    m.bereit = true;
    return true;
}

// --- Eigener Knoten 2: Master-Begrenzer (Limiter) + Spitzenpegel-Messer (M5c, Schritt 11) ---
// Verhindert Übersteuern auch bei 24 feuernden Gegnern + mehreren Explosionen gleichzeitig.
struct BegrenzerNode {
    ma_node_base basis{};
    ma_uint32 kanaele = KANAELE;
    float gain = 1.0f;
    std::atomic<float> spitzeVor{0.0f};
    std::atomic<float> spitzeNach{0.0f};
    std::atomic<float> aktuellerPegel{0.0f};
    std::atomic<int> eingriffe{0};
    bool bereit = false;

    void zuruecksetzen() {
        spitzeVor.store(0.0f, std::memory_order_relaxed);
        spitzeNach.store(0.0f, std::memory_order_relaxed);
        aktuellerPegel.store(0.0f, std::memory_order_relaxed);
        eingriffe.store(0, std::memory_order_relaxed);
    }
};

void begrenzerVerarbeite(ma_node* pNode, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut,
                         ma_uint32* pFrameCountOut) {
    (void)pFrameCountIn;
    auto* b = reinterpret_cast<BegrenzerNode*>(pNode);
    const ma_uint32 frames = *pFrameCountOut;
    const ma_uint32 ch = b->kanaele;
    const float* in = (ppFramesIn && ppFramesIn[0]) ? ppFramesIn[0] : nullptr;
    float* out = ppFramesOut[0];
    if (!in) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * ch * sizeof(float));
        return;
    }

    constexpr float SCHWELLE = 0.80f;  // ab -1,9 dBFS greift der weiche Begrenzer
    constexpr float DECKE = 0.96f;     // maximale Spitze: -0,35 dBFS (garantiert kein Clipping)
    constexpr float ANGRIFF = 0.08f;   // sehr schneller Angriff (~0,25 ms)
    constexpr float FREIGABE = 0.0004f; // weiches Loslassen (~52 ms)

    float gain = b->gain;
    float vorMax = 0.0f;
    float nachMax = 0.0f;
    int lokaleEingriffe = 0;

    for (ma_uint32 i = 0; i < frames; ++i) {
        float pegel = 0.0f;
        for (ma_uint32 c = 0; c < ch; ++c) {
            const float ax = std::fabs(in[i * ch + c]);
            if (ax > pegel) pegel = ax;
        }
        if (pegel > vorMax) vorMax = pegel;

        float zielGain = 1.0f;
        if (pegel > SCHWELLE) {
            const float begrenzt = SCHWELLE + (DECKE - SCHWELLE) * std::tanh((pegel - SCHWELLE) / 0.35f);
            zielGain = begrenzt / pegel;
            if (lokaleEingriffe == 0) lokaleEingriffe = 1;
        }
        const float rate = zielGain < gain ? ANGRIFF : FREIGABE;
        gain += (zielGain - gain) * rate;

        for (ma_uint32 c = 0; c < ch; ++c) {
            float y = in[i * ch + c] * gain;
            // Letzte Sicherheits-Stufe (Soft-Clip + harte Decke ±0,965)
            if (y > DECKE) y = DECKE + 0.005f * std::tanh((y - DECKE) * 8.0f);
            else if (y < -DECKE) y = -DECKE - 0.005f * std::tanh((-y - DECKE) * 8.0f);
            y = std::clamp(y, -0.97f, 0.97f);
            out[i * ch + c] = y;
            const float ay = std::fabs(y);
            if (ay > nachMax) nachMax = ay;
        }
    }
    b->gain = gain;
    if (vorMax > 0.0f) atomarMax(b->spitzeVor, vorMax);
    if (nachMax > 0.0f) {
        atomarMax(b->spitzeNach, nachMax);
        atomarMax(b->aktuellerPegel, nachMax);
    }
    if (lokaleEingriffe > 0) b->eingriffe.fetch_add(lokaleEingriffe, std::memory_order_relaxed);
}

ma_node_vtable BEGRENZER_VTABLE = {
    begrenzerVerarbeite,
    nullptr,
    1,
    1,
    0,
};

bool initBegrenzer(ma_node_graph* graph, BegrenzerNode& b) {
    ma_node_config cfg = ma_node_config_init();
    cfg.vtable = &BEGRENZER_VTABLE;
    cfg.pInputChannels = &b.kanaele;
    cfg.pOutputChannels = &b.kanaele;
    if (ma_node_init(graph, &cfg, nullptr, &b.basis) != MA_SUCCESS) return false;
    b.bereit = true;
    return true;
}

// Was pro Klang geladen wird und wie er klingt.
struct KlangPlan {
    const char* datei;  // Namensanfang im Sound-Ordner, nullptr = im Code erzeugt
    int varianten;      // datei_1 ... datei_N (0 = genau eine Datei ohne Nummer)
    const char* endung;
    int stimmen;        // so viele dürfen sich pro Variante überlappen
    float lautstaerke;
    float nahBereich;   // bis hierhin volle Lautstärke (Meter), nur für Klänge mit Ort
    KlangGruppe gruppe;
    bool raeumlichDumpf; // braucht zusätzlich dumpfe Stimmen für hinter Wänden / fern (M5c)
};

const KlangPlan PLAENE[] = {
    /* Testton          */ {nullptr, 0, "", 4, 1.0f, 4.0f, KlangGruppe::Menue, false},
    /* Schuss           */ {"shot", 4, ".wav", 4, 0.56f, 6.0f, KlangGruppe::Effekte, false},
    /* GegnerSchuss     */ {"enemy_shot", 3, ".wav", 5, 0.88f, 14.0f, KlangGruppe::Effekte, true},
    /* Nachladen        */ {"reload", 0, ".wav", 2, 0.55f, 4.0f, KlangGruppe::Effekte, false},
    /* LeerKlick        */ {nullptr, 0, "", 2, 0.50f, 4.0f, KlangGruppe::Effekte, false},
    /* Schritt          */ {"step", 5, ".ogg", 2, 0.48f, 4.0f, KlangGruppe::Effekte, true},
    /* Landung          */ {"landing", 3, ".ogg", 2, 0.65f, 4.0f, KlangGruppe::Effekte, false},
    /* Einschlag        */ {"impact", 5, ".ogg", 2, 0.62f, 6.0f, KlangGruppe::Effekte, true},
    /* TrefferKoerper   */ {"hit_body", 5, ".ogg", 2, 0.72f, 6.0f, KlangGruppe::Effekte, true},
    /* Hitmarker        */ {"hitmarker", 3, ".wav", 4, 0.68f, 4.0f, KlangGruppe::Treffer, false},
    /* Kopfschuss       */ {"headshot", 2, ".wav", 3, 0.78f, 4.0f, KlangGruppe::Treffer, false},
    /* Kill             */ {"kill", 2, ".wav", 3, 0.98f, 4.0f, KlangGruppe::Treffer, false},
    /* Schaden          */ {"damage", 3, ".ogg", 2, 0.78f, 4.0f, KlangGruppe::Effekte, false},
    /* Tod              */ {nullptr, 0, "", 1, 0.60f, 4.0f, KlangGruppe::Menue, false},
    /* SchussGedaempft  */ {nullptr, 0, "", 4, 0.68f, 6.0f, KlangGruppe::Effekte, false},
    /* SchrotSchuss     */ {"buckshot", 2, ".wav", 3, 0.74f, 6.0f, KlangGruppe::Effekte, true},
    /* GranatAbschuss   */ {nullptr, 0, "", 2, 0.78f, 4.0f, KlangGruppe::Effekte, false},
    /* Explosion        */ {"explosion", 2, ".wav", 4, 0.92f, 20.0f, KlangGruppe::Effekte, true},
    /* Umschalten       */ {nullptr, 0, "", 3, 0.42f, 4.0f, KlangGruppe::Effekte, false},
    /* MesserTreffer    */ {"knife_hit", 2, ".ogg", 2, 0.85f, 4.0f, KlangGruppe::Effekte, false},
    /* Wurf             */ {nullptr, 0, "", 3, 0.48f, 4.0f, KlangGruppe::Effekte, true},
    /* GranateStift     */ {"grenade_pin", 0, ".ogg", 2, 0.75f, 4.0f, KlangGruppe::Effekte, false},
    /* GranateAbprall   */ {"grenade_bounce", 3, ".wav", 3, 0.58f, 6.0f, KlangGruppe::Effekte, true},
    /* BlendKnall       */ {"flash_bang", 0, ".ogg", 2, 0.92f, 20.0f, KlangGruppe::Effekte, true},
    /* Pfeifen          */ {nullptr, 0, "", 1, 0.35f, 4.0f, KlangGruppe::Menue, false},
    /* RauchZischen     */ {nullptr, 0, "", 3, 0.48f, 6.0f, KlangGruppe::Effekte, true},
    /* PlatteKlett      */ {"plate_velcro", 0, ".wav", 2, 0.68f, 4.0f, KlangGruppe::Effekte, false},
    /* PlatteBruch      */ {"plate_break", 2, ".ogg", 2, 0.88f, 4.0f, KlangGruppe::Effekte, false},
    /* HelmTreffer      */ {"helmet_hit", 2, ".wav", 3, 0.68f, 8.0f, KlangGruppe::Effekte, true},
    /* MetallKlang      */ {"metal_ring", 3, ".ogg", 3, 0.35f, 4.0f, KlangGruppe::Effekte, true},
    /* Aufheben         */ {"revive", 0, ".ogg", 2, 0.75f, 4.0f, KlangGruppe::Effekte, false},
    /* WelleStart       */ {nullptr, 0, "", 1, 0.52f, 4.0f, KlangGruppe::Menue, false},
    /* WelleEnde        */ {nullptr, 0, "", 1, 0.52f, 4.0f, KlangGruppe::Menue, false},
    /* Entdeckt         */ {nullptr, 0, "", 2, 0.38f, 4.0f, KlangGruppe::Menue, false},
    // --- M4 ---
    /* SchussMp         */ {"shot_smg", 3, ".wav", 5, 0.52f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussSchrot     */ {"shot_buckshot", 2, ".wav", 3, 0.76f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussPistole    */ {"shot_pistol", 3, ".wav", 4, 0.60f, 6.0f, KlangGruppe::Effekte, false},
    /* MpGedaempft      */ {nullptr, 0, "", 5, 0.64f, 6.0f, KlangGruppe::Effekte, false},
    /* SchrotGedaempft  */ {nullptr, 0, "", 3, 0.78f, 6.0f, KlangGruppe::Effekte, false},
    /* PistoleGedaempft */ {nullptr, 0, "", 4, 0.56f, 6.0f, KlangGruppe::Effekte, false},
    /* PumpeZurueck     */ {"pump_back", 0, ".ogg", 2, 0.76f, 4.0f, KlangGruppe::Effekte, false},
    /* PumpeVor         */ {"pump_forward", 0, ".ogg", 2, 0.76f, 4.0f, KlangGruppe::Effekte, false},
    /* Patrone          */ {"round", 0, ".ogg", 3, 0.58f, 4.0f, KlangGruppe::Effekte, false},
    /* WaffeZiehen      */ {"weapon_draw", 0, ".ogg", 2, 0.58f, 4.0f, KlangGruppe::Effekte, false},
    /* NachladenPistole */ {"reload_pistol", 0, ".wav", 2, 0.54f, 4.0f, KlangGruppe::Effekte, false},
    // --- Sniper-Einschub ---
    /* SchussSniper     */ {"shot_sniper", 2, ".wav", 3, 0.85f, 8.0f, KlangGruppe::Effekte, false},
    /* SniperGedaempft  */ {nullptr, 0, "", 3, 0.82f, 8.0f, KlangGruppe::Effekte, false},
    // --- Neue Waffen (M249 LMG & M32 GL) ---
    /* SchussLmg        */ {nullptr, 0, "", 5, 0.64f, 8.0f, KlangGruppe::Effekte, false},
    /* LmgGedaempft     */ {nullptr, 0, "", 5, 0.72f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussGranatw.   */ {nullptr, 0, "", 3, 0.90f, 10.0f, KlangGruppe::Effekte, false},
    // --- Neue Waffen (SKS DMR & AS VAL) ---
    /* SchussDmr        */ {nullptr, 0, "", 4, 0.68f, 8.0f, KlangGruppe::Effekte, false},
    /* DmrGedaempft     */ {nullptr, 0, "", 4, 0.72f, 10.0f, KlangGruppe::Effekte, true},
    /* SchussVal        */ {nullptr, 0, "", 5, 0.62f, 5.0f, KlangGruppe::Effekte, false},
    // --- Neue Waffen (6er-Paket) ---
    /* SchussDeagle     */ {"shot_deagle", 3, ".wav", 4, 0.84f, 8.0f, KlangGruppe::Effekte, false},
    /* DeagleGedaempft  */ {nullptr, 0, "", 4, 0.62f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussRevolver   */ {nullptr, 0, "", 4, 0.82f, 8.0f, KlangGruppe::Effekte, false},
    /* SchussAa12       */ {nullptr, 0, "", 4, 0.76f, 7.0f, KlangGruppe::Effekte, false},
    /* Aa12Gedaempft    */ {nullptr, 0, "", 4, 0.76f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussP90        */ {nullptr, 0, "", 5, 0.54f, 6.0f, KlangGruppe::Effekte, false},
    /* P90Gedaempft     */ {nullptr, 0, "", 5, 0.64f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussVector     */ {nullptr, 0, "", 6, 0.50f, 6.0f, KlangGruppe::Effekte, false},
    /* VectorGedaempft  */ {nullptr, 0, "", 6, 0.60f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussArmbrust   */ {nullptr, 0, "", 3, 0.58f, 4.0f, KlangGruppe::Effekte, false},
    // --- M5a / M5c (geschichtet aus echten Aufnahmen) ---
    /* KopfschussKill   */ {"headshot_kill", 2, ".wav", 3, 1.00f, 4.0f, KlangGruppe::Treffer, false},
    /* Serie            */ {"streak", 0, ".wav", 2, 0.72f, 4.0f, KlangGruppe::Treffer, false},
    /* Medaille         */ {"medal", 0, ".wav", 4, 0.66f, 4.0f, KlangGruppe::Treffer, false},
    /* Herzschlag       */ {"heartbeat", 0, ".wav", 2, 0.82f, 4.0f, KlangGruppe::Menue, false},
    // --- M5c, Schritt 12: neue Klänge ---
    /* HitmarkerPanzer  */ {"hitmarker_armor", 2, ".wav", 4, 0.74f, 4.0f, KlangGruppe::Treffer, false},
    /* LevelAufstieg    */ {"level_up", 0, ".wav", 2, 0.74f, 4.0f, KlangGruppe::Menue, false},
    /* MagazinKnapp     */ {"magazine_low", 2, ".wav", 3, 0.60f, 4.0f, KlangGruppe::Effekte, false},
    /* HuelseMessing    */ {"casing_brass", 3, ".wav", 4, 0.50f, 4.0f, KlangGruppe::Effekte, false},
    /* HuelseSchrot     */ {"casing_buckshot", 2, ".wav", 3, 0.55f, 4.0f, KlangGruppe::Effekte, false},
    /* EinschlagMetall  */ {"impact_metal", 3, ".wav", 3, 0.68f, 7.0f, KlangGruppe::Effekte, true},
    /* EinschlagHolz    */ {"impact_wood", 3, ".wav", 3, 0.65f, 6.0f, KlangGruppe::Effekte, true},
    /* Querschlaeger    */ {"ricochet", 3, ".wav", 2, 0.56f, 9.0f, KlangGruppe::Effekte, true},
    /* KugelZisch       */ {"bullet_whizz", 3, ".wav", 3, 0.74f, 3.0f, KlangGruppe::Effekte, false},
    /* KoerperFall      */ {"body_fall", 3, ".wav", 3, 0.68f, 7.0f, KlangGruppe::Effekte, true},
    /* WaffeFall        */ {"weapon_drop", 2, ".wav", 3, 0.58f, 6.0f, KlangGruppe::Effekte, true},
    /* StoffSprint      */ {"cloth_sprint", 3, ".wav", 2, 0.34f, 4.0f, KlangGruppe::Effekte, false},
    /* Rutschen         */ {"slide", 2, ".wav", 2, 0.68f, 4.0f, KlangGruppe::Effekte, false},
    /* MenueKlick       */ {"menu_click", 0, ".wav", 3, 0.52f, 4.0f, KlangGruppe::Menue, false},
    /* MenueHover       */ {"menu_hover", 0, ".wav", 2, 0.30f, 4.0f, KlangGruppe::Menue, false},
    /* DurchladenZurueck*/ {"rack_1", 0, ".wav", 2, 0.72f, 4.0f, KlangGruppe::Effekte, false},
    /* DurchladenVor    */ {"rack_2", 0, ".wav", 2, 0.74f, 4.0f, KlangGruppe::Effekte, false},
    /* AtemEin          */ {"breath_in", 0, ".wav", 1, 0.55f, 4.0f, KlangGruppe::Effekte, false},
    /* AtemAus          */ {"breath_out", 0, ".wav", 1, 0.65f, 4.0f, KlangGruppe::Effekte, false},
    // --- M5c, Schritt 13: musikalische Akzente & Gegner-Funk/Ausrüstung ---
    /* AkzentWelle      */ {"accent_wave", 0, ".ogg", 1, 0.82f, 4.0f, KlangGruppe::Musik, false},
    /* AkzentEnde       */ {"accent_end", 0, ".ogg", 1, 0.86f, 4.0f, KlangGruppe::Musik, false},
    /* GegnerFunkKontakt*/ {"enemy_radio_contact", 7, ".wav", 2, 0.80f, 12.0f, KlangGruppe::Effekte, true},
    /* GegnerFunkGranate*/ {"enemy_radio_grenade", 5, ".wav", 2, 0.92f, 15.0f, KlangGruppe::Effekte, true},
    /* GegnerFunkKampf  */ {"enemy_radio_combat", 10, ".wav", 2, 0.78f, 12.0f, KlangGruppe::Effekte, true},
    /* GegnerAusruestung*/ {"enemy_equipment", 3, ".wav", 3, 0.36f, 5.5f, KlangGruppe::Effekte, true},
    /* GegnerSchmerz    */ {"enemy_pain", 8, ".wav", 3, 0.66f, 10.0f, KlangGruppe::Effekte, true},
    /* BomberSchrei     */ {nullptr, 0, "", 3, 0.96f, 18.0f, KlangGruppe::Effekte, true},
    /* BomberRuf        */ {nullptr, 0, "", 3, 0.96f, 18.0f, KlangGruppe::Effekte, true},
    /* BomberPiep       */ {nullptr, 0, "", 3, 0.92f, 14.0f, KlangGruppe::Effekte, false},
    // --- Juggernaut-Spezialklänge (prozedural erzeugt) ---
    /* JuggernautSchritt*/ {nullptr, 0, "", 4, 0.96f, 16.0f, KlangGruppe::Effekte, true},
    /* JuggernautAnlauf */ {nullptr, 0, "", 3, 0.94f, 22.0f, KlangGruppe::Effekte, true},
    /* JuggernautHorn   */ {nullptr, 0, "", 2, 0.90f, 28.0f, KlangGruppe::Effekte, true},
    /* JuggernautSchuss */ {nullptr, 0, "", 6, 0.84f, 18.0f, KlangGruppe::Effekte, true},
    // --- Taktisches Audio-Feedback (prozedural erzeugt) ---
    /* PanzerungBruch   */ {nullptr, 0, "", 3, 1.00f, 4.0f, KlangGruppe::Treffer, false},
    /* WellenCountdown  */ {nullptr, 0, "", 2, 0.62f, 4.0f, KlangGruppe::Menue, false},
    /* WellenCountdownDr*/ {nullptr, 0, "", 2, 0.72f, 4.0f, KlangGruppe::Menue, false},
    // --- Alt-Referenzen für die Klangprobe (Alt vs. Neu) ---
    /* AltSchuss        */ {"alt_shot", 0, ".wav", 2, 0.55f, 6.0f, KlangGruppe::Effekte, false},
    /* AltSchussMp      */ {"alt_shot_smg", 0, ".wav", 2, 0.50f, 6.0f, KlangGruppe::Effekte, false},
    /* AltSchussSchrot  */ {"alt_shot_buckshot", 0, ".wav", 2, 0.75f, 6.0f, KlangGruppe::Effekte, false},
    /* AltSchussPistole */ {"alt_shot_pistol", 0, ".wav", 2, 0.55f, 6.0f, KlangGruppe::Effekte, false},
    /* AltHitmarker     */ {nullptr, 0, "", 2, 0.55f, 4.0f, KlangGruppe::Treffer, false},
    /* AltKopfschuss    */ {nullptr, 0, "", 2, 0.60f, 4.0f, KlangGruppe::Treffer, false},
    /* AltKill          */ {nullptr, 0, "", 2, 0.65f, 4.0f, KlangGruppe::Treffer, false},
    /* AltKopfschussKill*/ {nullptr, 0, "", 2, 0.70f, 4.0f, KlangGruppe::Treffer, false},
    /* AltSerie         */ {nullptr, 0, "", 2, 0.45f, 4.0f, KlangGruppe::Treffer, false},
    /* AltMedaille      */ {nullptr, 0, "", 2, 0.40f, 4.0f, KlangGruppe::Treffer, false},
    /* AltHerzschlag    */ {nullptr, 0, "", 2, 0.80f, 4.0f, KlangGruppe::Menue, false},
    // --- Mega-Update (v9): prozedural synthetisiert in ton_ausruestung / ton_events / ton_koop_ping ---
    /* SchussRpg        */ {nullptr, 0, "", 3, 0.96f, 14.0f, KlangGruppe::Effekte, true},
    /* MolotovBruch     */ {nullptr, 0, "", 3, 0.82f, 10.0f, KlangGruppe::Effekte, true},
    /* FeuerKnistern    */ {nullptr, 0, "", 4, 0.46f, 8.0f, KlangGruppe::Effekte, true},
    /* C4Kleben         */ {nullptr, 0, "", 3, 0.65f, 5.0f, KlangGruppe::Effekte, false},
    /* C4Zuender        */ {nullptr, 0, "", 2, 0.78f, 4.0f, KlangGruppe::Effekte, false},
    /* ClaymoreStellen  */ {nullptr, 0, "", 2, 0.68f, 5.0f, KlangGruppe::Effekte, false},
    /* ClaymoreKlick    */ {nullptr, 0, "", 3, 0.88f, 10.0f, KlangGruppe::Effekte, true},
    /* StimInjektion    */ {nullptr, 0, "", 2, 0.76f, 4.0f, KlangGruppe::Effekte, false},
    /* KisteAufstellen  */ {nullptr, 0, "", 3, 0.78f, 8.0f, KlangGruppe::Effekte, true},
    /* Stromausfall     */ {nullptr, 0, "", 1, 0.92f, 4.0f, KlangGruppe::Menue, false},
    /* StromAn          */ {nullptr, 0, "", 1, 0.85f, 4.0f, KlangGruppe::Menue, false},
    /* UavStart         */ {nullptr, 0, "", 2, 0.80f, 4.0f, KlangGruppe::Menue, false},
    /* UavPuls          */ {nullptr, 0, "", 2, 0.45f, 4.0f, KlangGruppe::Menue, false},
    /* MoerserPfeifen   */ {nullptr, 0, "", 4, 0.88f, 20.0f, KlangGruppe::Effekte, true},
    /* BeuteDrop        */ {nullptr, 0, "", 3, 0.76f, 12.0f, KlangGruppe::Treffer, false},
    /* AuftragStart     */ {nullptr, 0, "", 2, 0.82f, 4.0f, KlangGruppe::Menue, false},
    /* AuftragErfolg    */ {nullptr, 0, "", 2, 0.88f, 4.0f, KlangGruppe::Treffer, false},
    /* OverdriveAktiv   */ {nullptr, 0, "", 2, 0.86f, 4.0f, KlangGruppe::Treffer, false},
    /* PingSignal       */ {nullptr, 0, "", 4, 0.72f, 4.0f, KlangGruppe::Menue, false},
    /* WerkbankOeffnen  */ {nullptr, 0, "", 2, 0.42f, 4.0f, KlangGruppe::Menue, false},
    /* WerkbankSchliessen*/{nullptr, 0, "", 2, 0.38f, 4.0f, KlangGruppe::Menue, false},
    // --- Boss-Offensive Phase 1 (28.11.2026: Pyromane, Phantom, Techniker/Pionier) ---
    /* PyroFlamme       */ {"pyro_flame", 0, ".wav", 4, 0.84f, 12.0f, KlangGruppe::Effekte, true},
    /* PyroTankExplosion*/ {"pyro_tank_explosion", 0, ".wav", 3, 1.00f, 24.0f, KlangGruppe::Effekte, true},
    /* PhantomTeleport  */ {"phantom_teleport", 0, ".wav", 3, 1.00f, 18.0f, KlangGruppe::Effekte, true},
    /* PhantomKatanaZieh*/ {"phantom_katana_draw", 0, ".wav", 3, 0.94f, 14.0f, KlangGruppe::Effekte, true},
    /* PhantomKatanaHieb*/ {"phantom_katana_slash", 0, ".wav", 3, 0.96f, 14.0f, KlangGruppe::Effekte, true},
    /* SentryAufbau     */ {"sentry_deploy", 0, ".wav", 3, 0.88f, 14.0f, KlangGruppe::Effekte, true},
    /* SentryZiel       */ {"sentry_target", 0, ".wav", 4, 0.88f, 18.0f, KlangGruppe::Effekte, false},
    /* SentrySchuss     */ {"sentry_shot", 0, ".wav", 6, 0.82f, 16.0f, KlangGruppe::Effekte, true},
    /* DrohneExplosion  */ {"drone_explosion", 0, ".wav", 3, 0.95f, 18.0f, KlangGruppe::Effekte, true},
    /* EmpExplosion     */ {"emp_explosion", 0, ".wav", 3, 0.96f, 20.0f, KlangGruppe::Effekte, true},
    // --- Spieler-Spezialwaffe M2 Flammenwerfer ---
    /* SchussFlammenw.  */ {"pyro_flame", 0, ".wav", 6, 0.58f, 10.0f, KlangGruppe::Effekte, true},
    // --- Boss-Offensive Phase 2: Kommandant VEX (prozedural synthetisiert in audio_events.cpp) ---
    /* VexAnkuendigung  */ {nullptr, 0, "", 2, 0.96f, 4.0f, KlangGruppe::Menue, false},
    /* VexDuesen        */ {nullptr, 0, "", 2, 0.92f, 28.0f, KlangGruppe::Effekte, true},
    /* VexLandung       */ {nullptr, 0, "", 2, 1.00f, 30.0f, KlangGruppe::Effekte, true},
    /* VexPhaseWechsel  */ {nullptr, 0, "", 2, 0.98f, 26.0f, KlangGruppe::Effekte, true},
    /* VexOverdrive     */ {nullptr, 0, "", 2, 0.96f, 26.0f, KlangGruppe::Effekte, false},
    /* VexLaser         */ {nullptr, 0, "", 3, 0.96f, 24.0f, KlangGruppe::Effekte, false},
    /* VexFackel        */ {nullptr, 0, "", 3, 0.88f, 18.0f, KlangGruppe::Effekte, true},
    /* VexRaketen       */ {nullptr, 0, "", 3, 0.96f, 24.0f, KlangGruppe::Effekte, false},
    /* VexStromausfallH.*/ {nullptr, 0, "", 2, 0.96f, 4.0f, KlangGruppe::Menue, false},
    /* VexSchildUeberl. */ {nullptr, 0, "", 2, 0.94f, 22.0f, KlangGruppe::Effekte, false},
    /* VexSchildBruch   */ {nullptr, 0, "", 2, 0.98f, 24.0f, KlangGruppe::Effekte, false},
    /* VexModulZerstoert*/ {nullptr, 0, "", 3, 1.00f, 24.0f, KlangGruppe::Effekte, false},
    /* VexExoSprung     */ {nullptr, 0, "", 2, 0.96f, 24.0f, KlangGruppe::Effekte, true},
    /* VexLeibwaechterR.*/ {nullptr, 0, "", 2, 0.94f, 4.0f, KlangGruppe::Menue, false},
    /* VexBesiegt       */ {nullptr, 0, "", 2, 0.98f, 4.0f, KlangGruppe::Menue, false},
    /* PhantomShurikenW.*/ {nullptr, 0, "", 4, 0.92f, 18.0f, KlangGruppe::Effekte, true},
    /* EmpKnistern      */ {nullptr, 0, "", 2, 0.44f, 4.0f, KlangGruppe::Effekte, false},
    // --- Grundgerüst 29.11.2026: reserviert für die Feature-Gruppen (Klang erzeugen in deren szene-Datei) ---
    /* SanitaeterAufst. */ {nullptr, 0, "", 2, 0.80f, 8.0f, KlangGruppe::Effekte, false},
    /* SanitaeterSummen */ {nullptr, 0, "", 2, 0.40f, 6.0f, KlangGruppe::Effekte, false},
    /* SpezialMagLaden  */ {nullptr, 0, "", 2, 0.80f, 4.0f, KlangGruppe::Effekte, false},
    /* SpezialMagSchuss */ {nullptr, 0, "", 4, 0.70f, 8.0f, KlangGruppe::Effekte, false},
    /* AdrenalinAufst.  */ {nullptr, 0, "", 2, 0.90f, 4.0f, KlangGruppe::Effekte, false},
    /* StoerImpulsUeber.*/ {nullptr, 0, "", 2, 0.90f, 4.0f, KlangGruppe::Effekte, false},
    /* StoerImpulsWelle */ {nullptr, 0, "", 2, 0.95f, 4.0f, KlangGruppe::Effekte, false},
    /* NapalmAnflug     */ {nullptr, 0, "", 2, 0.90f, 30.0f, KlangGruppe::Effekte, false},
    /* NapalmEinschlag  */ {nullptr, 0, "", 3, 1.00f, 30.0f, KlangGruppe::Effekte, true},
    /* NapalmBrennen    */ {nullptr, 0, "", 6, 0.55f, 18.0f, KlangGruppe::Effekte, true},
    /* SpSentryAufbau   */ {nullptr, 0, "", 2, 0.80f, 10.0f, KlangGruppe::Effekte, false},
    /* SpSentrySchuss   */ {nullptr, 0, "", 5, 0.60f, 10.0f, KlangGruppe::Effekte, false},
    /* SpSentryKaputt   */ {nullptr, 0, "", 2, 0.85f, 12.0f, KlangGruppe::Effekte, false},
    /* JaegerDrohneStart*/ {nullptr, 0, "", 3, 0.70f, 8.0f, KlangGruppe::Effekte, false},
    /* JaegerDrohneSurr.*/ {nullptr, 0, "", 3, 0.45f, 8.0f, KlangGruppe::Effekte, false},
    /* JaegerDrohneExpl.*/ {nullptr, 0, "", 3, 0.95f, 20.0f, KlangGruppe::Effekte, false},
    /* AnzugAn          */ {nullptr, 0, "", 2, 0.90f, 4.0f, KlangGruppe::Effekte, false},
    /* AnzugAus         */ {nullptr, 0, "", 2, 0.80f, 4.0f, KlangGruppe::Effekte, false},
    /* AnzugSchritt     */ {nullptr, 0, "", 3, 0.60f, 8.0f, KlangGruppe::Effekte, false},
    /* MinigunAnlauf    */ {nullptr, 0, "", 2, 0.80f, 10.0f, KlangGruppe::Effekte, false},
    /* MinigunSchuss    */ {nullptr, 0, "", 6, 0.62f, 10.0f, KlangGruppe::Effekte, false},
    /* MinigunAuslauf   */ {nullptr, 0, "", 2, 0.70f, 10.0f, KlangGruppe::Effekte, false},
    /* MinigunLeer      */ {nullptr, 0, "", 2, 0.70f, 4.0f, KlangGruppe::Effekte, false},
    // --- Eigene Boss-Stimmen (30.11.2026: 4 Mini-Bosse + Kommandant VEX, 33 WAVs) ---
    /* BossJuggernautSp.*/ {"boss_juggernaut_spawn", 1, ".wav", 1, 0.96f, 26.0f, KlangGruppe::Effekte, true},
    /* BossJuggernautMg */ {"boss_juggernaut_minigun", 2, ".wav", 1, 0.96f, 24.0f, KlangGruppe::Effekte, true},
    /* BossJuggernautKf */ {"boss_juggernaut_combat", 1, ".wav", 1, 0.92f, 22.0f, KlangGruppe::Effekte, true},
    /* BossJuggernautHm */ {"boss_juggernaut_helmet", 1, ".wav", 1, 0.98f, 26.0f, KlangGruppe::Effekte, true},
    /* BossJuggernautTd */ {"boss_juggernaut_death", 1, ".wav", 1, 0.98f, 28.0f, KlangGruppe::Effekte, true},
    /* BossPyroSpawn    */ {"boss_pyro_spawn", 1, ".wav", 1, 0.96f, 24.0f, KlangGruppe::Effekte, true},
    /* BossPyroFlamme   */ {"boss_pyro_flame", 1, ".wav", 1, 0.94f, 22.0f, KlangGruppe::Effekte, true},
    /* BossPyroGranate  */ {"boss_pyro_grenade", 2, ".wav", 1, 0.96f, 24.0f, KlangGruppe::Effekte, true},
    /* BossPyroTank     */ {"boss_pyro_tank", 1, ".wav", 1, 1.00f, 28.0f, KlangGruppe::Effekte, true},
    /* BossPyroTod      */ {"boss_pyro_death", 1, ".wav", 1, 0.96f, 26.0f, KlangGruppe::Effekte, true},
    /* BossPhantomSpawn */ {"boss_phantom_spawn", 1, ".wav", 1, 0.94f, 22.0f, KlangGruppe::Effekte, false},
    /* BossPhantomTelep */ {"boss_phantom_teleport", 2, ".wav", 1, 1.00f, 18.0f, KlangGruppe::Effekte, false},
    /* BossPhantomKat.  */ {"boss_phantom_katana", 1, ".wav", 1, 0.98f, 18.0f, KlangGruppe::Effekte, false},
    /* BossPhantomKampf */ {"boss_phantom_combat", 1, ".wav", 1, 0.92f, 22.0f, KlangGruppe::Effekte, true},
    /* BossPhantomTod   */ {"boss_phantom_death", 1, ".wav", 1, 0.96f, 24.0f, KlangGruppe::Effekte, false},
    /* BossTechnikerSp. */ {"boss_technician_spawn", 1, ".wav", 1, 0.94f, 24.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerSn. */ {"boss_technician_sentry", 1, ".wav", 1, 0.94f, 24.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerEmp */ {"boss_technician_emp", 1, ".wav", 1, 0.96f, 26.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerDr. */ {"boss_technician_drone", 1, ".wav", 1, 1.00f, 28.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerTod */ {"boss_technician_death", 1, ".wav", 1, 0.96f, 26.0f, KlangGruppe::Effekte, true},
    /* BossVexLandung   */ {"boss_vex_landing", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexLaser     */ {"boss_vex_laser", 1, ".wav", 1, 0.96f, 36.0f, KlangGruppe::Effekte, false},
    /* BossVexPhase2    */ {"boss_vex_phase2", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexRaketen   */ {"boss_vex_rockets", 1, ".wav", 1, 0.98f, 36.0f, KlangGruppe::Effekte, false},
    /* BossVexSchild    */ {"boss_vex_shield", 1, ".wav", 1, 0.96f, 36.0f, KlangGruppe::Effekte, false},
    /* BossVexStromausf */ {"boss_vex_blackout", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexPhase3    */ {"boss_vex_phase3", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexLeibw.    */ {"boss_vex_bodyguards", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexModul     */ {"boss_vex_module", 1, ".wav", 1, 0.98f, 38.0f, KlangGruppe::Effekte, false},
    /* BossVexTod       */ {"boss_vex_death", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
};
static_assert(sizeof(PLAENE) / sizeof(PLAENE[0]) == static_cast<std::size_t>(Klang::ANZAHL),
              "PLAENE muss exakt Klang::ANZAHL Eintraege haben");

bool istHohePrioritaet(Klang k) {
    switch (k) {
    case Klang::Kill:
    case Klang::KopfschussKill:
    case Klang::Serie:
    case Klang::LevelAufstieg:
    case Klang::Entdeckt:
    case Klang::GegnerFunkGranate:
    case Klang::JuggernautHorn:
    case Klang::JuggernautAnlauf:
    case Klang::PanzerungBruch:
    case Klang::Stromausfall:
    case Klang::AuftragStart:
    case Klang::AuftragErfolg:
    case Klang::OverdriveAktiv:
    case Klang::PyroTankExplosion:
    case Klang::PhantomTeleport:
    case Klang::PhantomKatanaZiehen:
    case Klang::PhantomKatanaHieb:
    case Klang::PhantomShurikenWurf:
    case Klang::SentryZiel:
    case Klang::DrohneExplosion:
    case Klang::EmpExplosion:
    case Klang::VexAnkuendigung:
    case Klang::VexLandung:
    case Klang::VexPhaseWechsel:
    case Klang::VexOverdrive:
    case Klang::VexLaser:
    case Klang::VexRaketen:
    case Klang::VexStromausfallHack:
    case Klang::VexSchildUeberladung:
    case Klang::VexSchildBruch:
    case Klang::VexModulZerstoert:
    case Klang::VexExoSprung:
    case Klang::VexLeibwaechterRuf:
    case Klang::VexBesiegt:
    case Klang::BossJuggernautSpawn:
    case Klang::BossJuggernautMinigun:
    case Klang::BossJuggernautKampf:
    case Klang::BossJuggernautHelm:
    case Klang::BossJuggernautTod:
    case Klang::BossPyroSpawn:
    case Klang::BossPyroFlamme:
    case Klang::BossPyroGranate:
    case Klang::BossPyroTank:
    case Klang::BossPyroTod:
    case Klang::BossPhantomSpawn:
    case Klang::BossPhantomTeleport:
    case Klang::BossPhantomKatana:
    case Klang::BossPhantomKampf:
    case Klang::BossPhantomTod:
    case Klang::BossTechnikerSpawn:
    case Klang::BossTechnikerSentry:
    case Klang::BossTechnikerEmp:
    case Klang::BossTechnikerDrohne:
    case Klang::BossTechnikerTod:
    case Klang::BossVexLandung:
    case Klang::BossVexLaser:
    case Klang::BossVexPhase2:
    case Klang::BossVexRaketen:
    case Klang::BossVexSchild:
    case Klang::BossVexStromausfall:
    case Klang::BossVexPhase3:
    case Klang::BossVexLeibwaechter:
    case Klang::BossVexModul:
    case Klang::BossVexTod:
        return true;
    default:
        return false;
    }
}

// Gedämpfte Schüsse werden aus der normalen Aufnahme derselben Waffe errechnet.
Klang gedaempftAus(Klang klang) {
    switch (klang) {
    case Klang::SchussGedaempft: return Klang::Schuss;
    case Klang::SchussMpGedaempft: return Klang::SchussMp;
    case Klang::SchussSchrotGedaempft: return Klang::SchussSchrot;
    case Klang::SchussPistoleGedaempft: return Klang::SchussPistole;
    case Klang::SchussSniperGedaempft: return Klang::SchussSniper;
    case Klang::SchussLmgGedaempft: return Klang::SchussLmg;
    case Klang::SchussDmrGedaempft: return Klang::SchussDmr;
    case Klang::SchussDeagleGedaempft: return Klang::SchussDeagle;
    case Klang::SchussAa12Gedaempft: return Klang::SchussAa12;
    case Klang::SchussP90Gedaempft: return Klang::SchussP90;
    case Klang::SchussVectorGedaempft: return Klang::SchussVector;
    default: return Klang::ANZAHL;
    }
}

bool ladeDatei(const std::string& pfad, Aufnahme* aufnahme) {
    ma_decoder_config einstellung = ma_decoder_config_init(ma_format_f32, 0, RATE);
    ma_uint64 laenge = 0;
    void* daten = nullptr;
    if (ma_decode_file(pfad.c_str(), &einstellung, &laenge, &daten) != MA_SUCCESS || !daten || laenge == 0) {
        if (daten) ma_free(daten, nullptr);
        return false;
    }
    const int kanaele = static_cast<int>(einstellung.channels);
    const float* werte = static_cast<const float*>(daten);
    aufnahme->kanaele = kanaele;
    aufnahme->daten.assign(werte, werte + laenge * static_cast<ma_uint64>(kanaele));
    ma_free(daten, nullptr);
    return true;
}

struct Stimme {
    ma_audio_buffer puffer{};
    ma_sound sound{};
    bool bereit = false;
    bool testtonLief = false;
};

struct KlangDaten {
    std::vector<Aufnahme> varianten;
    std::vector<std::vector<std::unique_ptr<Stimme>>> stimmen;      // normaler / klarer Weg
    std::vector<std::vector<std::unique_ptr<Stimme>>> dumpfStimmen; // gedämpfter Weg (hinter Wänden / fern)
    std::size_t naechsteVariante = 0;
    std::vector<std::size_t> naechsteStimme;
    std::vector<std::size_t> naechsteDumpfStimme;
};

} // namespace

struct Ton::Innen {
    ma_context context{};
    bool contextBereit = false;
    ma_engine engine{};
    bool engineBereit = false;
    std::string soundOrdner;
    float lautstaerke = 1.0f;
    bool stumm = false;
    float gruppen[static_cast<int>(KlangGruppe::ANZAHL)] = {1.0f, 1.0f, 1.0f, 1.0f};

    // --- M5c, Schritt 11: vollständiger Klang-Graph (nach starte() komplett fest verdrahtet) ---
    // weltKlar  --bus0(1.0)--> gesundheitVerteiler --bus0/bus1(tiefpass)--> gruppenMesser[Effekte] --┐
    //           --bus1(hall)--> hallKnoten --> hallMesser --> gesundheitVerteiler                     │
    // weltDumpf --> dumpfVerteiler --bus0(1.0)--> gesundheitVerteiler                                  +--> begrenzer --> Ausgang
    //                              --bus1(max(hall,0.28))--> hallKnoten                               │
    // Treffer / Musik / Menue ------------------------------------------> gruppenMesser[...] --------┘
    BegrenzerNode begrenzer{};
    MesserNode gruppenMesser[static_cast<int>(KlangGruppe::ANZAHL)]{};
    MesserNode hallMesser{};
    ma_splitter_node gesundheitVerteiler{};
    ma_lpf_node gesundheitTiefpass{};
    ma_splitter_node weltKlar{};
    ma_lpf_node weltDumpf{};
    ma_splitter_node dumpfVerteiler{};
    ma_reverb_node hallKnoten{};

    bool begrenzerBereit = false;
    bool gruppenBereit = false;
    bool gesundheitBereit = false;
    bool raumBereit = false;
    bool hallBereit = false;

    Vec3 hoererOrt{};
    float hallAnteil = 0.05f;
    float duckRest = 0.0f; // kurzes Absenken der Effekte, wenn ein wichtiger Ton kommt

    struct DauerStrom {
        ma_sound sound{};
        bool bereit = false;
        bool laeuft = false;
        float pegel = 0.0f;
        float ziel = 0.0f;
        float basisLautstaerke = 0.25f;
    };
    DauerStrom umgebung[3]{}; // Wind, Industrie, Halle
    DauerStrom musik{};       // Menü- & Werkbank-Musik („Pondering the Cosmos“)
    bool umgebungBereit = false;
    bool musikBereit = false;
    bool musikAktiv = false;

    KlangDaten klaenge[static_cast<int>(Klang::ANZAHL)];
    TonStatus status;
};

Ton::Ton() = default;

Ton::~Ton() {
    beende();
}

std::vector<std::string> Ton::ausgabeGeraete() {
    std::vector<std::string> liste;
    ma_context ctx{};
    if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) return liste;
    ma_device_info* wiedergabe = nullptr;
    ma_uint32 anzahl = 0;
    if (ma_context_get_devices(&ctx, &wiedergabe, &anzahl, nullptr, nullptr) == MA_SUCCESS && wiedergabe) {
        for (ma_uint32 i = 0; i < anzahl; ++i) {
            if (wiedergabe[i].name[0] != '\0') liste.emplace_back(wiedergabe[i].name);
        }
    }
    ma_context_uninit(&ctx);
    return liste;
}

bool Ton::starte(const std::string& soundOrdner, std::string* fehler, const std::string& geraetName) {
    beende();
    innen_ = new Innen();
    innen_->soundOrdner = soundOrdner;

    ma_engine_config einstellung = ma_engine_config_init();
    einstellung.listenerCount = 1;
    einstellung.channels = KANAELE;
    einstellung.sampleRate = RATE;
    einstellung.periodSizeInMilliseconds = 10;

    // Gewähltes Ausgabegerät suchen (M5d, Schritt 15.4). Ist es nicht mehr angeschlossen, greift der Standard.
    ma_device_id gewaehlteId{};
    if (!geraetName.empty() && ma_context_init(nullptr, 0, nullptr, &innen_->context) == MA_SUCCESS) {
        innen_->contextBereit = true;
        ma_device_info* wiedergabe = nullptr;
        ma_uint32 anzahl = 0;
        if (ma_context_get_devices(&innen_->context, &wiedergabe, &anzahl, nullptr, nullptr) == MA_SUCCESS && wiedergabe) {
            for (ma_uint32 i = 0; i < anzahl; ++i) {
                if (geraetName == wiedergabe[i].name) {
                    gewaehlteId = wiedergabe[i].id;
                    einstellung.pContext = &innen_->context;
                    einstellung.pPlaybackDeviceID = &gewaehlteId;
                    break;
                }
            }
        }
        if (!einstellung.pPlaybackDeviceID) {
            ma_context_uninit(&innen_->context);
            innen_->contextBereit = false;
        }
    }

    if (ma_engine_init(&einstellung, &innen_->engine) != MA_SUCCESS) {
        // Fallback auf Systemstandard, falls das gewählte Gerät nicht geöffnet werden konnte.
        const bool warGeraet = einstellung.pPlaybackDeviceID != nullptr;
        if (innen_->contextBereit) {
            ma_context_uninit(&innen_->context);
            innen_->contextBereit = false;
        }
        if (warGeraet) {
            einstellung.pContext = nullptr;
            einstellung.pPlaybackDeviceID = nullptr;
        }
        if (!warGeraet || ma_engine_init(&einstellung, &innen_->engine) != MA_SUCCESS) {
            if (fehler) *fehler = "Kein Ausgabegerät für Sound gefunden.";
            delete innen_;
            innen_ = nullptr;
            return false;
        }
    }
    innen_->engineBereit = true;
    TonStatus& s = innen_->status;

    ma_node_graph* graph = ma_engine_get_node_graph(&innen_->engine);
    const ma_uint32 rate = ma_engine_get_sample_rate(&innen_->engine);
    ma_node* ausgang = ma_engine_get_endpoint(&innen_->engine);

    // 1. Master-Begrenzer direkt vor dem Ausgang
    if (initBegrenzer(graph, innen_->begrenzer) &&
        ma_node_attach_output_bus(&innen_->begrenzer.basis, 0, ausgang, 0) == MA_SUCCESS) {
        innen_->begrenzerBereit = true;
    }
    ma_node* masterEingang = innen_->begrenzerBereit ? static_cast<ma_node*>(&innen_->begrenzer.basis) : ausgang;

    // 2. Vier Gruppen-Busse (Effekte, Treffer, Musik, Menue) -> Master-Begrenzer
    bool alleGruppenOk = true;
    for (int g = 0; g < static_cast<int>(KlangGruppe::ANZAHL); ++g) {
        if (!initMesser(graph, innen_->gruppenMesser[g]) ||
            ma_node_attach_output_bus(&innen_->gruppenMesser[g].basis, 0, masterEingang, 0) != MA_SUCCESS) {
            alleGruppenOk = false;
        }
    }
    innen_->gruppenBereit = alleGruppenOk;
    ma_node* effekteEingang = innen_->gruppenBereit
                                  ? static_cast<ma_node*>(&innen_->gruppenMesser[static_cast<int>(KlangGruppe::Effekte)].basis)
                                  : masterEingang;

    // 3. Gesundheits-Dämpfung (Verteiler + 700-Hz-Tiefpass -> Effekte-Bus)
    {
        ma_splitter_node_config vc = ma_splitter_node_config_init(KANAELE);
        ma_lpf_node_config tc = ma_lpf_node_config_init(KANAELE, rate, 700.0, 2);
        if (ma_splitter_node_init(graph, &vc, nullptr, &innen_->gesundheitVerteiler) == MA_SUCCESS) {
            if (ma_lpf_node_init(graph, &tc, nullptr, &innen_->gesundheitTiefpass) == MA_SUCCESS) {
                const bool ok = ma_node_attach_output_bus(&innen_->gesundheitVerteiler, 0, effekteEingang, 0) == MA_SUCCESS &&
                                ma_node_attach_output_bus(&innen_->gesundheitVerteiler, 1, &innen_->gesundheitTiefpass, 0) == MA_SUCCESS &&
                                ma_node_attach_output_bus(&innen_->gesundheitTiefpass, 0, effekteEingang, 0) == MA_SUCCESS;
                ma_node_set_output_bus_volume(&innen_->gesundheitVerteiler, 0, 1.0f);
                ma_node_set_output_bus_volume(&innen_->gesundheitVerteiler, 1, 0.0f);
                if (ok) {
                    innen_->gesundheitBereit = true;
                } else {
                    ma_lpf_node_uninit(&innen_->gesundheitTiefpass, nullptr);
                    ma_splitter_node_uninit(&innen_->gesundheitVerteiler, nullptr);
                }
            } else {
                ma_splitter_node_uninit(&innen_->gesundheitVerteiler, nullptr);
            }
        }
    }
    ma_node* weltZiel = innen_->gesundheitBereit ? static_cast<ma_node*>(&innen_->gesundheitVerteiler) : effekteEingang;

    // 4. Raum-Hall (verblib / ma_reverb_node) + Klar-/Dumpf-Wege (für Hall, Entfernung & Dämpfung hinter Wänden)
    {
        ma_splitter_node_config klarCfg = ma_splitter_node_config_init(KANAELE);
        ma_lpf_node_config dumpfLpfCfg = ma_lpf_node_config_init(KANAELE, rate, 920.0, 2);
        ma_splitter_node_config dumpfCfg = ma_splitter_node_config_init(KANAELE);
        ma_reverb_node_config hallCfg = ma_reverb_node_config_init(KANAELE, rate);

        const bool initKlar = ma_splitter_node_init(graph, &klarCfg, nullptr, &innen_->weltKlar) == MA_SUCCESS;
        const bool initDumpfLpf = initKlar && ma_lpf_node_init(graph, &dumpfLpfCfg, nullptr, &innen_->weltDumpf) == MA_SUCCESS;
        const bool initDumpfSp = initDumpfLpf && ma_splitter_node_init(graph, &dumpfCfg, nullptr, &innen_->dumpfVerteiler) == MA_SUCCESS;
        const bool initHallM = initDumpfSp && initMesser(graph, innen_->hallMesser);
        const bool initHall = initHallM && ma_reverb_node_init(graph, &hallCfg, nullptr, &innen_->hallKnoten) == MA_SUCCESS;

        if (initHall) {
            verblib_set_room_size(&innen_->hallKnoten.reverb, 0.72f);
            verblib_set_damping(&innen_->hallKnoten.reverb, 0.45f);
            verblib_set_width(&innen_->hallKnoten.reverb, 0.85f);
            verblib_set_wet(&innen_->hallKnoten.reverb, 1.0f);
            verblib_set_dry(&innen_->hallKnoten.reverb, 0.0f);

            const bool verbunden =
                ma_node_attach_output_bus(&innen_->weltKlar, 0, weltZiel, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&innen_->weltKlar, 1, &innen_->hallKnoten, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&innen_->weltDumpf, 0, &innen_->dumpfVerteiler, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&innen_->dumpfVerteiler, 0, weltZiel, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&innen_->dumpfVerteiler, 1, &innen_->hallKnoten, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&innen_->hallKnoten, 0, &innen_->hallMesser.basis, 0) == MA_SUCCESS &&
                ma_node_attach_output_bus(&innen_->hallMesser.basis, 0, weltZiel, 0) == MA_SUCCESS;
            if (verbunden) {
                ma_node_set_output_bus_volume(&innen_->weltKlar, 0, 1.0f);
                ma_node_set_output_bus_volume(&innen_->weltKlar, 1, innen_->hallAnteil);
                ma_node_set_output_bus_volume(&innen_->dumpfVerteiler, 0, 1.0f);
                ma_node_set_output_bus_volume(&innen_->dumpfVerteiler, 1, std::max(innen_->hallAnteil, 0.28f));
                innen_->raumBereit = true;
                innen_->hallBereit = true;
            }
        }
        if (!innen_->raumBereit) {
            if (initHall) ma_reverb_node_uninit(&innen_->hallKnoten, nullptr);
            if (initHallM) {
                ma_node_uninit(&innen_->hallMesser.basis, nullptr);
                innen_->hallMesser.bereit = false;
            }
            if (initDumpfSp) ma_splitter_node_uninit(&innen_->dumpfVerteiler, nullptr);
            if (initDumpfLpf) ma_lpf_node_uninit(&innen_->weltDumpf, nullptr);
            if (initKlar) ma_splitter_node_uninit(&innen_->weltKlar, nullptr);
        }
    }

    auto erstelleStimme = [&](const Aufnahme& aufnahme, const KlangPlan& plan, ma_node* zielBus) -> std::unique_ptr<Stimme> {
        auto stimme = std::make_unique<Stimme>();
        ma_audio_buffer_config pufferEinstellung = ma_audio_buffer_config_init(
            ma_format_f32, static_cast<ma_uint32>(aufnahme.kanaele), static_cast<ma_uint64>(aufnahme.laenge()),
            aufnahme.daten.data(), nullptr);
        pufferEinstellung.sampleRate = RATE;
        if (ma_audio_buffer_init(&pufferEinstellung, &stimme->puffer) != MA_SUCCESS) return nullptr;
        if (ma_sound_init_from_data_source(&innen_->engine, &stimme->puffer, 0, nullptr, &stimme->sound) != MA_SUCCESS) {
            ma_audio_buffer_uninit(&stimme->puffer);
            return nullptr;
        }
        if (zielBus) ma_node_attach_output_bus(&stimme->sound, 0, zielBus, 0);
        ma_sound_set_min_distance(&stimme->sound, plan.nahBereich);
        ma_sound_set_max_distance(&stimme->sound, 250.0f);
        stimme->bereit = true;
        return stimme;
    };

    for (int k = 0; k < static_cast<int>(Klang::ANZAHL); ++k) {
        const KlangPlan& plan = PLAENE[k];
        KlangDaten& daten = innen_->klaenge[k];

        if (const Klang quelle = gedaempftAus(static_cast<Klang>(k)); quelle != Klang::ANZAHL) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(quelle)].varianten) {
                if (!schuss.daten.empty()) daten.varianten.push_back(daempfe(schuss));
            }
        } else if (static_cast<Klang>(k) == Klang::SchussLmg) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(Klang::Schuss)].varianten) {
                if (!schuss.daten.empty()) daten.varianten.push_back(vertiefeLmg(schuss));
            }
        } else if (static_cast<Klang>(k) == Klang::SchussDmr) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(Klang::Schuss)].varianten) {
                if (!schuss.daten.empty()) daten.varianten.push_back(formeDmr(schuss));
            }
        } else if (static_cast<Klang>(k) == Klang::SchussVal) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(Klang::Schuss)].varianten) {
                if (!schuss.daten.empty()) daten.varianten.push_back(formeVal(schuss));
            }
        } else if (static_cast<Klang>(k) == Klang::SchussRevolver) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(Klang::SchussSniper)].varianten) {
                if (!schuss.daten.empty()) {
                    daten.varianten.push_back(formeSchussVariante(schuss, 1.08, 0.65, 115.0f, 0.30f, 1800.0f, 0.22f, 1.32f));
                }
            }
        } else if (static_cast<Klang>(k) == Klang::SchussAa12) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(Klang::SchussSchrot)].varianten) {
                if (!schuss.daten.empty()) {
                    daten.varianten.push_back(formeSchussVariante(schuss, 0.94, 0.52, 85.0f, 0.28f, 1200.0f, 0.14f, 1.28f));
                }
            }
        } else if (static_cast<Klang>(k) == Klang::SchussP90) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(Klang::SchussMp)].varianten) {
                if (!schuss.daten.empty()) {
                    daten.varianten.push_back(formeSchussVariante(schuss, 1.14, 0.34, 155.0f, 0.14f, 2200.0f, 0.16f, 1.15f));
                }
            }
        } else if (static_cast<Klang>(k) == Klang::SchussVector) {
            for (const Aufnahme& schuss : innen_->klaenge[static_cast<int>(Klang::SchussMp)].varianten) {
                if (!schuss.daten.empty()) {
                    daten.varianten.push_back(formeSchussVariante(schuss, 1.24, 0.26, 175.0f, 0.10f, 2550.0f, 0.14f, 1.12f));
                }
            }
        } else if (static_cast<Klang>(k) == Klang::BomberSchrei || static_cast<Klang>(k) == Klang::BomberRuf) {
            // Optionale eigene Sprachaufnahmen (z. B. bomber_scream.wav / bomber_scream_1.wav / .ogg):
            // Sind keine Dateien vorhanden, greift lautlos die erzeugte Fassung (ohne fehlende Dateien zu melden).
            if (!soundOrdner.empty()) {
                const char* basis = static_cast<Klang>(k) == Klang::BomberSchrei ? "bomber_scream" : "bomber_call";
                for (const char* endung : {".wav", ".ogg"}) {
                    Aufnahme a;
                    if (ladeDatei(soundOrdner + "/" + basis + endung, &a)) {
                        daten.varianten.push_back(std::move(a));
                        ++s.dateienGeladen;
                    }
                    for (int v = 1; v <= 8; ++v) {
                        Aufnahme av;
                        if (ladeDatei(soundOrdner + "/" + basis + "_" + std::to_string(v) + endung, &av)) {
                            daten.varianten.push_back(std::move(av));
                            ++s.dateienGeladen;
                        }
                    }
                }
            }
            if (daten.varianten.empty()) daten.varianten.push_back(erzeugeKlang(static_cast<Klang>(k)));
        } else if (!plan.datei) {
            daten.varianten.push_back(erzeugeKlang(static_cast<Klang>(k)));
        } else if (!soundOrdner.empty()) {
            const int anzahl = plan.varianten > 0 ? plan.varianten : 1;
            for (int v = 1; v <= anzahl; ++v) {
                std::string pfad = soundOrdner + "/" + plan.datei;
                if (plan.varianten > 0) pfad += "_" + std::to_string(v);
                pfad += plan.endung;
                Aufnahme aufnahme;
                if (ladeDatei(pfad, &aufnahme)) {
                    if (static_cast<Klang>(k) == Klang::KopfschussKill) verstaerkeKopfschussKill(aufnahme);
                    daten.varianten.push_back(std::move(aufnahme));
                    ++s.dateienGeladen;
                } else {
                    if (s.dateienFehlen++ == 0) s.fehlendeDatei = pfad;
                }
            }
        } else {
            // Kein Sound-Ordner (reiner Testlauf): auf erzeugte Fassung ausweichen, falls vorhanden.
            Aufnahme ersatz = erzeugeKlang(static_cast<Klang>(k));
            if (!ersatz.daten.empty()) daten.varianten.push_back(std::move(ersatz));
        }

        // Ziel-Bus für diese Klang-Gruppe bestimmen.
        const bool istWelt = plan.gruppe == KlangGruppe::Effekte;
        ma_node* zielKlar = nullptr;
        if (istWelt) {
            zielKlar = innen_->raumBereit ? static_cast<ma_node*>(&innen_->weltKlar) : weltZiel;
        } else if (innen_->gruppenBereit) {
            zielKlar = &innen_->gruppenMesser[static_cast<int>(plan.gruppe)].basis;
        } else {
            zielKlar = masterEingang;
        }

        daten.stimmen.resize(daten.varianten.size());
        daten.naechsteStimme.assign(daten.varianten.size(), 0);
        if (istWelt && plan.raeumlichDumpf && innen_->raumBereit) {
            daten.dumpfStimmen.resize(daten.varianten.size());
            daten.naechsteDumpfStimme.assign(daten.varianten.size(), 0);
        }

        for (std::size_t v = 0; v < daten.varianten.size(); ++v) {
            const Aufnahme& aufnahme = daten.varianten[v];
            if (aufnahme.daten.empty()) continue;
            for (int n = 0; n < plan.stimmen; ++n) {
                if (auto st = erstelleStimme(aufnahme, plan, zielKlar)) {
                    if (istWelt) ++s.stimmenAmVerteiler;
                    else ++s.stimmenDirekt;
                    daten.stimmen[v].push_back(std::move(st));
                }
            }
            if (!daten.dumpfStimmen.empty()) {
                const int dumpfAnzahl = std::max(2, (plan.stimmen + 1) / 2);
                for (int n = 0; n < dumpfAnzahl; ++n) {
                    if (auto st = erstelleStimme(aufnahme, plan, &innen_->weltDumpf)) {
                        ++s.stimmenDumpf;
                        daten.dumpfStimmen[v].push_back(std::move(st));
                    }
                }
            }
        }
    }

    // 5. M5c, Schritt 13: Umgebungs-Loops (Wind, Industrie, Halle) und Musik-Kandidaten (A/B/C) als Stream.
    if (!soundOrdner.empty()) {
        auto ladeStrom = [&](Innen::DauerStrom& strom, const char* datei, ma_node* zielBus, float basis) -> bool {
            const std::string pfad = soundOrdner + "/" + datei;
            const ma_uint32 flags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;
            if (ma_sound_init_from_file(&innen_->engine, pfad.c_str(), flags, nullptr, nullptr, &strom.sound) != MA_SUCCESS) {
                if (s.dateienFehlen++ == 0) s.fehlendeDatei = pfad;
                return false;
            }
            if (zielBus) ma_node_attach_output_bus(&strom.sound, 0, zielBus, 0);
            ma_sound_set_looping(&strom.sound, MA_TRUE);
            ma_sound_set_volume(&strom.sound, 0.0f);
            strom.basisLautstaerke = basis;
            strom.bereit = true;
            ++s.dateienGeladen;
            return true;
        };
        const char* umgebungDateien[3] = {"ambience_wind.ogg", "ambience_industrial.ogg", "ambience_hall.ogg"};
        int umgebungOk = 0;
        for (int i = 0; i < 3; ++i) {
            if (ladeStrom(innen_->umgebung[i], umgebungDateien[i], weltZiel, 0.28f)) ++umgebungOk;
        }
        innen_->umgebungBereit = umgebungOk == 3;

        ma_node* musikZiel = innen_->gruppenBereit
                                 ? static_cast<ma_node*>(&innen_->gruppenMesser[static_cast<int>(KlangGruppe::Musik)].basis)
                                 : masterEingang;
        innen_->musikBereit = ladeStrom(innen_->musik, "music_menu.ogg", musikZiel, 0.50f);
    }

    s.laeuft = true;
    s.daempfungBereit = innen_->gesundheitBereit;
    s.hallBereit = innen_->hallBereit;
    s.begrenzerBereit = innen_->begrenzerBereit;
    s.umgebungBereit = innen_->umgebungBereit;
    s.musikBereit = innen_->musikBereit;
    s.hallAnteil = innen_->hallAnteil;
    ma_device* geraet = ma_engine_get_device(&innen_->engine);
    if (geraet) {
        char name[MA_MAX_DEVICE_NAME_LENGTH + 1] = {};
        if (ma_device_get_name(geraet, ma_device_type_playback, name, sizeof name, nullptr) == MA_SUCCESS) {
            s.geraet = name;
        }
        s.abtastrate = static_cast<int>(geraet->playback.internalSampleRate);
        if (geraet->playback.internalSampleRate > 0) {
            s.pufferMs = 1000.0 * geraet->playback.internalPeriodSizeInFrames / geraet->playback.internalSampleRate;
        }
    }
    return true;
}

void Ton::beende() {
    if (!innen_) return;
    // 1. Erst alle Klänge abbauen
    auto leereStimmen = [](std::vector<std::vector<std::unique_ptr<Stimme>>>& liste) {
        for (auto& variante : liste) {
            for (auto& stimme : variante) {
                if (!stimme->bereit) continue;
                ma_sound_uninit(&stimme->sound);
                ma_audio_buffer_uninit(&stimme->puffer);
            }
        }
        liste.clear();
    };
    for (KlangDaten& daten : innen_->klaenge) {
        leereStimmen(daten.stimmen);
        leereStimmen(daten.dumpfStimmen);
    }
    for (int i = 0; i < 3; ++i) {
        if (innen_->umgebung[i].bereit) {
            ma_sound_uninit(&innen_->umgebung[i].sound);
            innen_->umgebung[i].bereit = false;
        }
    }
    if (innen_->musik.bereit) {
        ma_sound_uninit(&innen_->musik.sound);
        innen_->musik.bereit = false;
    }
    // 2. Dann alle Knoten im Graph in umgekehrter Reihenfolge
    if (innen_->raumBereit) {
        ma_reverb_node_uninit(&innen_->hallKnoten, nullptr);
        if (innen_->hallMesser.bereit) ma_node_uninit(&innen_->hallMesser.basis, nullptr);
        ma_splitter_node_uninit(&innen_->dumpfVerteiler, nullptr);
        ma_lpf_node_uninit(&innen_->weltDumpf, nullptr);
        ma_splitter_node_uninit(&innen_->weltKlar, nullptr);
        innen_->raumBereit = false;
        innen_->hallBereit = false;
    }
    if (innen_->gesundheitBereit) {
        ma_lpf_node_uninit(&innen_->gesundheitTiefpass, nullptr);
        ma_splitter_node_uninit(&innen_->gesundheitVerteiler, nullptr);
        innen_->gesundheitBereit = false;
    }
    for (int g = 0; g < static_cast<int>(KlangGruppe::ANZAHL); ++g) {
        if (innen_->gruppenMesser[g].bereit) ma_node_uninit(&innen_->gruppenMesser[g].basis, nullptr);
    }
    if (innen_->begrenzer.bereit) ma_node_uninit(&innen_->begrenzer.basis, nullptr);
    // 3. Zuletzt die Engine und ggf. der Kontext
    if (innen_->engineBereit) ma_engine_uninit(&innen_->engine);
    if (innen_->contextBereit) ma_context_uninit(&innen_->context);
    delete innen_;
    innen_ = nullptr;
}

bool Ton::wechsleGeraet(const std::string& geraetName, std::string* fehler) {
    if (!innen_) return starte("assets/sounds", fehler, geraetName);
    const std::string ordner = innen_->soundOrdner;
    const float laut = innen_->lautstaerke;
    const bool stumm = innen_->stumm;
    const float g0 = innen_->gruppen[0], g1 = innen_->gruppen[1], g2 = innen_->gruppen[2], g3 = innen_->gruppen[3];
    const float hall = innen_->hallAnteil;
    const bool musik = innen_->musikAktiv;
    const float u0 = innen_->umgebung[0].ziel, u1 = innen_->umgebung[1].ziel, u2 = innen_->umgebung[2].ziel;
    if (!starte(ordner, fehler, geraetName)) return false;
    setzeLautstaerke(laut);
    setzeStumm(stumm);
    setzeGruppenLautstaerken(g0, g1, g2, g3);
    setzeHall(hall);
    setzeUmgebung(u0, u1, u2);
    setzeMusik(musik);
    return true;
}

void Ton::setzeHoerer(Vec3 ort, Vec3 blick) {
    if (!innen_) return;
    innen_->hoererOrt = ort;
    ma_engine_listener_set_position(&innen_->engine, 0, ort.x, ort.y, ort.z);
    ma_engine_listener_set_direction(&innen_->engine, 0, blick.x, blick.y, blick.z);
    ma_engine_listener_set_world_up(&innen_->engine, 0, 0.0f, 1.0f, 0.0f);
}

void Ton::setzeLautstaerke(float lautstaerke) {
    if (!innen_) return;
    innen_->lautstaerke = std::clamp(lautstaerke, 0.0f, 1.0f);
    ma_engine_set_volume(&innen_->engine, innen_->stumm ? 0.0f : innen_->lautstaerke);
}

void Ton::setzeStumm(bool stumm) {
    if (!innen_) return;
    if (innen_->stumm == stumm) return;
    innen_->stumm = stumm;
    ma_engine_set_volume(&innen_->engine, innen_->stumm ? 0.0f : innen_->lautstaerke);
}

void Ton::setzeGruppenLautstaerken(float effekte, float treffer, float musik, float menue) {
    if (!innen_) return;
    innen_->gruppen[0] = std::clamp(effekte, 0.0f, 1.0f);
    innen_->gruppen[1] = std::clamp(treffer, 0.0f, 1.0f);
    innen_->gruppen[2] = std::clamp(musik, 0.0f, 1.0f);
    innen_->gruppen[3] = std::clamp(menue, 0.0f, 1.0f);
    if (!innen_->gruppenBereit) return;
    innen_->gruppenMesser[static_cast<int>(KlangGruppe::Effekte)].zielLautstaerke.store(innen_->gruppen[0],
                                                                                        std::memory_order_relaxed);
    innen_->gruppenMesser[static_cast<int>(KlangGruppe::Treffer)].zielLautstaerke.store(innen_->gruppen[1],
                                                                                        std::memory_order_relaxed);
    innen_->gruppenMesser[static_cast<int>(KlangGruppe::Musik)].zielLautstaerke.store(innen_->gruppen[2],
                                                                                      std::memory_order_relaxed);
    innen_->gruppenMesser[static_cast<int>(KlangGruppe::Menue)].zielLautstaerke.store(innen_->gruppen[3],
                                                                                      std::memory_order_relaxed);
}

float serienTonhoehe(int kills) {
    const int stufe = kills < 2 ? 0 : (kills > 6 ? 4 : kills - 2);
    return std::pow(2.0f, 2.0f * static_cast<float>(stufe) / 12.0f);
}

void Ton::setzeDaempfung(float anteil) {
    if (!innen_ || !innen_->gesundheitBereit) return;
    const float d = std::clamp(anteil, 0.0f, 1.0f);
    ma_node_set_output_bus_volume(&innen_->gesundheitVerteiler, 0, 1.0f - 0.65f * d);
    ma_node_set_output_bus_volume(&innen_->gesundheitVerteiler, 1, 0.65f * d);
}

void Ton::setzeHall(float anteil) {
    if (!innen_) return;
    innen_->hallAnteil = std::clamp(anteil, 0.0f, 1.0f);
    innen_->status.hallAnteil = innen_->hallAnteil;
    if (!innen_->raumBereit) return;
    ma_node_set_output_bus_volume(&innen_->weltKlar, 1, innen_->hallAnteil);
    // Verdeckte und ferne Klänge bekommen immer mindestens einen dezenten Raum-Nachhall (außer wenn Hall komplett 0 ist).
    const float dumpfHall = innen_->hallAnteil > 0.001f ? std::max(innen_->hallAnteil, 0.28f) : 0.0f;
    ma_node_set_output_bus_volume(&innen_->dumpfVerteiler, 1, dumpfHall);
}

void Ton::setzeUmgebung(float wind, float industrie, float halle) {
    if (!innen_) return;
    innen_->umgebung[0].ziel = std::clamp(wind, 0.0f, 1.0f);
    innen_->umgebung[1].ziel = std::clamp(industrie, 0.0f, 1.0f);
    innen_->umgebung[2].ziel = std::clamp(halle, 0.0f, 1.0f);
}

void Ton::setzeMusik(bool aktiv) {
    if (!innen_) return;
    innen_->musikAktiv = aktiv;
    innen_->musik.ziel = aktiv ? 1.0f : 0.0f;
}

void Ton::aktualisiere(float deltaSek) {
    if (!innen_) return;
    const float dt = std::clamp(deltaSek, 0.0f, 0.1f);
    // Kurzes Ducking der Welt-Effekte sanft wieder lösen, damit wichtige Töne nie untergehen.
    if (innen_->duckRest > 0.0f) {
        innen_->duckRest = std::max(0.0f, innen_->duckRest - dt);
        const float duck = innen_->duckRest > 0.0f ? 0.78f : 1.0f;
        innen_->gruppenMesser[static_cast<int>(KlangGruppe::Effekte)].duckFaktor.store(duck, std::memory_order_relaxed);
    }
    // Umgebungs-Loops weich überblenden (nie Stille, aber kein hartes Umschalten zwischen Zonen).
    for (int i = 0; i < 3; ++i) {
        Innen::DauerStrom& st = innen_->umgebung[i];
        if (!st.bereit) continue;
        st.pegel += (st.ziel - st.pegel) * std::min(1.0f, dt * 2.5f);
        if (st.ziel > 0.002f && !st.laeuft) {
            ma_sound_start(&st.sound);
            st.laeuft = true;
        }
        if (st.laeuft) {
            ma_sound_set_volume(&st.sound, st.pegel * st.basisLautstaerke);
            if (st.ziel <= 0.002f && st.pegel < 0.003f) {
                st.pegel = 0.0f;
                ma_sound_set_volume(&st.sound, 0.0f);
                ma_sound_stop(&st.sound);
                st.laeuft = false;
            }
        }
    }
    // Menü-/Werkbank-Musik weich ein- und ausblenden (im Gefecht immer aus).
    if (innen_->musik.bereit) {
        Innen::DauerStrom& st = innen_->musik;
        const float rate = st.ziel > st.pegel ? 1.8f : 2.8f;
        st.pegel += (st.ziel - st.pegel) * std::min(1.0f, dt * rate);
        if (st.ziel > 0.002f && !st.laeuft) {
            ma_sound_start(&st.sound);
            st.laeuft = true;
        }
        if (st.laeuft) {
            ma_sound_set_volume(&st.sound, st.pegel * st.basisLautstaerke);
            if (st.ziel <= 0.002f && st.pegel < 0.003f) {
                st.pegel = 0.0f;
                ma_sound_set_volume(&st.sound, 0.0f);
                ma_sound_stop(&st.sound);
                st.laeuft = false;
            }
        }
    }
    // Live-Pegel für die Klangprobe sanft abfallen lassen.
    const float alt = innen_->begrenzer.aktuellerPegel.load(std::memory_order_relaxed);
    innen_->begrenzer.aktuellerPegel.store(alt * std::exp(-dt * 6.0f), std::memory_order_relaxed);
}

void Ton::zuruecksetzeMessung() {
    if (!innen_) return;
    innen_->begrenzer.zuruecksetzen();
    innen_->hallMesser.zuruecksetzen();
    for (int g = 0; g < static_cast<int>(KlangGruppe::ANZAHL); ++g) innen_->gruppenMesser[g].zuruecksetzen();
    innen_->status.klaengeVerdeckt = 0;
    innen_->status.klaengeFern = 0;
}

void Ton::spiele(Klang klang, const Vec3* ort, float lautstaerke, float tonhoehe, float verzoegerung, bool verdeckt) {
    if (!innen_) return;
    const int k = static_cast<int>(klang);
    KlangDaten& daten = innen_->klaenge[k];
    if (daten.stimmen.empty()) return;

    if (istHohePrioritaet(klang)) {
        const bool starkDucken = klang == Klang::Kill || klang == Klang::KopfschussKill || klang == Klang::PanzerungBruch;
        innen_->duckRest = starkDucken ? 0.26f : 0.20f;
        const float duck = starkDucken ? 0.68f : 0.78f;
        innen_->gruppenMesser[static_cast<int>(KlangGruppe::Effekte)].duckFaktor.store(duck, std::memory_order_relaxed);
    }

    const float abstand = ort ? laenge(*ort - innen_->hoererOrt) : 0.0f;
    const bool fern = ort && abstand > FERN_ABSTAND;
    const bool nutzeDumpf = ort && (verdeckt || fern) && !daten.dumpfStimmen.empty();
    if (verdeckt && ort) ++innen_->status.klaengeVerdeckt;
    if (fern) ++innen_->status.klaengeFern;

    const std::size_t v = daten.naechsteVariante++ % daten.stimmen.size();
    auto& pool = nutzeDumpf ? daten.dumpfStimmen[v] : daten.stimmen[v];
    if (pool.empty()) return;
    auto& zeiger = nutzeDumpf ? daten.naechsteDumpfStimme[v] : daten.naechsteStimme[v];
    const std::size_t n = zeiger++ % pool.size();
    Stimme& stimme = *pool[n];

    if (klang == Klang::Testton && stimme.testtonLief && ma_sound_at_end(&stimme.sound)) ++innen_->status.toeneZuEnde;
    ma_sound_stop(&stimme.sound);
    ma_sound_seek_to_pcm_frame(&stimme.sound, 0);
    // Hinter einer Wand leiser (56 %); in der Ferne übernimmt zusätzlich der 3D-Abfall.
    const float verdecktFaktor = (verdeckt && ort) ? 0.56f : 1.0f;
    ma_sound_set_volume(&stimme.sound, PLAENE[k].lautstaerke * lautstaerke * verdecktFaktor);
    ma_sound_set_pitch(&stimme.sound, tonhoehe);
    if (ort) {
        ma_sound_set_spatialization_enabled(&stimme.sound, MA_TRUE);
        ma_sound_set_position(&stimme.sound, ort->x, ort->y, ort->z);
    } else {
        ma_sound_set_spatialization_enabled(&stimme.sound, MA_FALSE);
    }
    const ma_uint64 jetzt = ma_engine_get_time_in_pcm_frames(&innen_->engine);
    const ma_uint64 start = jetzt + static_cast<ma_uint64>((verzoegerung > 0.0f ? verzoegerung : 0.0f) * RATE);
    ma_sound_set_start_time_in_pcm_frames(&stimme.sound, start);
    ma_sound_set_stop_time_in_pcm_frames(&stimme.sound, ~static_cast<ma_uint64>(0));
    if (ma_sound_start(&stimme.sound) == MA_SUCCESS) {
        ++innen_->status.klaengeGestartet;
        if (klang == Klang::Testton) {
            stimme.testtonLief = true;
            ++innen_->status.toeneGestartet;
        }
    }
}

int Ton::schreibeErzeugteKlaenge(const std::string& ordner) {
    // 16 Bit, ein Kanal, 48 kHz (schreibt die 10 erzeugten Referenz-Töne aus M5a, Schritt 6).
    auto schreibe = [&](const std::string& name, const Aufnahme& a, double tonhoehe) {
        if (a.daten.empty()) return 0;
        std::vector<short> werte;
        const double laenge = static_cast<double>(a.daten.size()) / tonhoehe;
        for (std::size_t i = 0; i < static_cast<std::size_t>(laenge); ++i) {
            const double q = static_cast<double>(i) * tonhoehe;
            const std::size_t j = static_cast<std::size_t>(q);
            const double f = q - static_cast<double>(j);
            const double x0 = a.daten[std::min(j, a.daten.size() - 1)], x1 = a.daten[std::min(j + 1, a.daten.size() - 1)];
            const double x = std::clamp(x0 + (x1 - x0) * f, -1.0, 1.0);
            werte.push_back(static_cast<short>(std::lround(x * 32767.0)));
        }
        std::FILE* datei = std::fopen((ordner + "/" + name + ".wav").c_str(), "wb");
        if (!datei) return 0;
        const std::uint32_t daten = static_cast<std::uint32_t>(werte.size() * 2), rate = RATE, bytes = RATE * 2;
        const std::uint32_t riff = 36 + daten, fmt = 16;
        const std::uint16_t pcm = 1, kanaele = 1, block = 2, bits = 16;
        std::fwrite("RIFF", 1, 4, datei);
        std::fwrite(&riff, 4, 1, datei);
        std::fwrite("WAVEfmt ", 1, 8, datei);
        std::fwrite(&fmt, 4, 1, datei);
        std::fwrite(&pcm, 2, 1, datei);
        std::fwrite(&kanaele, 2, 1, datei);
        std::fwrite(&rate, 4, 1, datei);
        std::fwrite(&bytes, 4, 1, datei);
        std::fwrite(&block, 2, 1, datei);
        std::fwrite(&bits, 2, 1, datei);
        std::fwrite("data", 1, 4, datei);
        std::fwrite(&daten, 4, 1, datei);
        std::fwrite(werte.data(), 2, werte.size(), datei);
        std::fclose(datei);
        return 1;
    };
    int anzahl = 0;
    anzahl += schreibe("kill", erzeugeKlang(Klang::AltKill), 1.0);
    anzahl += schreibe("kopfschuss_treffer", erzeugeKlang(Klang::AltKopfschuss), 1.0);
    anzahl += schreibe("kopfschuss_kill", erzeugeKlang(Klang::AltKopfschussKill), 1.0);
    for (int kills = 2; kills <= 6; ++kills) {
        anzahl += schreibe("serie_" + std::to_string(kills), erzeugeKlang(Klang::AltSerie), serienTonhoehe(kills));
    }
    anzahl += schreibe("medaille", erzeugeKlang(Klang::AltMedaille), 1.0);
    anzahl += schreibe("herzschlag", erzeugeKlang(Klang::AltHerzschlag), 1.0);
    return anzahl;
}

TonStatus Ton::status() {
    if (!innen_) return TonStatus{};
    for (auto& variante : innen_->klaenge[static_cast<int>(Klang::Testton)].stimmen) {
        for (auto& stimme : variante) {
            if (stimme->testtonLief && ma_sound_at_end(&stimme->sound)) {
                stimme->testtonLief = false;
                ++innen_->status.toeneZuEnde;
            }
        }
    }
    innen_->status.hallAnteil = innen_->hallAnteil;
    innen_->status.hallRmsDb = innen_->hallMesser.rmsDb();
    innen_->status.spitzeVorBegrenzer = innen_->begrenzer.spitzeVor.load(std::memory_order_relaxed);
    innen_->status.spitzeNachBegrenzer = innen_->begrenzer.spitzeNach.load(std::memory_order_relaxed);
    innen_->status.aktuellerPegel = innen_->begrenzer.aktuellerPegel.load(std::memory_order_relaxed);
    innen_->status.begrenzerEingriffe = innen_->begrenzer.eingriffe.load(std::memory_order_relaxed);
    for (int g = 0; g < static_cast<int>(KlangGruppe::ANZAHL); ++g) {
        innen_->status.gruppenRmsDb[g] = innen_->gruppenMesser[g].rmsDb();
    }
    innen_->status.umgebungBereit = innen_->umgebungBereit;
    innen_->status.musikBereit = innen_->musikBereit;
    for (int i = 0; i < 3; ++i) innen_->status.umgebungPegel[i] = innen_->umgebung[i].pegel;
    innen_->status.musikAktiv = innen_->musikAktiv;
    return innen_->status;
}

} // namespace milly
