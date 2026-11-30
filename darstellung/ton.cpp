#include "darstellung/ton.h"
#include "darstellung/ton_extras.h"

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
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr int RATE = 48000;
constexpr ma_uint32 KANAELE = 2;
constexpr double ZWEI_PI = 6.283185307179586;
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

// Ein Klang als fertige Zahlenreihe im Speicher.
struct Aufnahme {
    std::vector<float> daten;
    int kanaele = 1;
    ma_uint64 laenge() const { return daten.size() / static_cast<std::size_t>(kanaele); }
};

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
    /* Schuss           */ {"schuss", 4, ".wav", 4, 0.56f, 6.0f, KlangGruppe::Effekte, false},
    /* GegnerSchuss     */ {"gegner_schuss", 3, ".wav", 5, 0.88f, 14.0f, KlangGruppe::Effekte, true},
    /* Nachladen        */ {"nachladen", 0, ".wav", 2, 0.55f, 4.0f, KlangGruppe::Effekte, false},
    /* LeerKlick        */ {nullptr, 0, "", 2, 0.50f, 4.0f, KlangGruppe::Effekte, false},
    /* Schritt          */ {"schritt", 5, ".ogg", 2, 0.48f, 4.0f, KlangGruppe::Effekte, true},
    /* Landung          */ {"landung", 3, ".ogg", 2, 0.65f, 4.0f, KlangGruppe::Effekte, false},
    /* Einschlag        */ {"einschlag", 5, ".ogg", 2, 0.62f, 6.0f, KlangGruppe::Effekte, true},
    /* TrefferKoerper   */ {"treffer_koerper", 5, ".ogg", 2, 0.72f, 6.0f, KlangGruppe::Effekte, true},
    /* Hitmarker        */ {"hitmarker", 3, ".wav", 4, 0.68f, 4.0f, KlangGruppe::Treffer, false},
    /* Kopfschuss       */ {"kopfschuss", 2, ".wav", 3, 0.78f, 4.0f, KlangGruppe::Treffer, false},
    /* Kill             */ {"kill", 2, ".wav", 3, 0.98f, 4.0f, KlangGruppe::Treffer, false},
    /* Schaden          */ {"schaden", 3, ".ogg", 2, 0.78f, 4.0f, KlangGruppe::Effekte, false},
    /* Tod              */ {nullptr, 0, "", 1, 0.60f, 4.0f, KlangGruppe::Menue, false},
    /* SchussGedaempft  */ {nullptr, 0, "", 4, 0.68f, 6.0f, KlangGruppe::Effekte, false},
    /* SchrotSchuss     */ {"schrot", 2, ".wav", 3, 0.74f, 6.0f, KlangGruppe::Effekte, true},
    /* GranatAbschuss   */ {nullptr, 0, "", 2, 0.78f, 4.0f, KlangGruppe::Effekte, false},
    /* Explosion        */ {"explosion", 2, ".wav", 4, 0.92f, 20.0f, KlangGruppe::Effekte, true},
    /* Umschalten       */ {nullptr, 0, "", 3, 0.42f, 4.0f, KlangGruppe::Effekte, false},
    /* MesserTreffer    */ {"messer_treffer", 2, ".ogg", 2, 0.85f, 4.0f, KlangGruppe::Effekte, false},
    /* Wurf             */ {nullptr, 0, "", 3, 0.48f, 4.0f, KlangGruppe::Effekte, true},
    /* GranateStift     */ {"granate_stift", 0, ".ogg", 2, 0.75f, 4.0f, KlangGruppe::Effekte, false},
    /* GranateAbprall   */ {"granate_abprall", 3, ".wav", 3, 0.58f, 6.0f, KlangGruppe::Effekte, true},
    /* BlendKnall       */ {"blend_knall", 0, ".ogg", 2, 0.92f, 20.0f, KlangGruppe::Effekte, true},
    /* Pfeifen          */ {nullptr, 0, "", 1, 0.35f, 4.0f, KlangGruppe::Menue, false},
    /* RauchZischen     */ {nullptr, 0, "", 3, 0.48f, 6.0f, KlangGruppe::Effekte, true},
    /* PlatteKlett      */ {"platte_klett", 0, ".wav", 2, 0.68f, 4.0f, KlangGruppe::Effekte, false},
    /* PlatteBruch      */ {"platte_bruch", 2, ".ogg", 2, 0.88f, 4.0f, KlangGruppe::Effekte, false},
    /* HelmTreffer      */ {"helm_treffer", 2, ".wav", 3, 0.68f, 8.0f, KlangGruppe::Effekte, true},
    /* MetallKlang      */ {"metall_klang", 3, ".ogg", 3, 0.35f, 4.0f, KlangGruppe::Effekte, true},
    /* Aufheben         */ {"aufheben", 0, ".ogg", 2, 0.75f, 4.0f, KlangGruppe::Effekte, false},
    /* WelleStart       */ {nullptr, 0, "", 1, 0.52f, 4.0f, KlangGruppe::Menue, false},
    /* WelleEnde        */ {nullptr, 0, "", 1, 0.52f, 4.0f, KlangGruppe::Menue, false},
    /* Entdeckt         */ {nullptr, 0, "", 2, 0.38f, 4.0f, KlangGruppe::Menue, false},
    // --- M4 ---
    /* SchussMp         */ {"schuss_mp", 3, ".wav", 5, 0.52f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussSchrot     */ {"schuss_schrot", 2, ".wav", 3, 0.76f, 6.0f, KlangGruppe::Effekte, false},
    /* SchussPistole    */ {"schuss_pistole", 3, ".wav", 4, 0.60f, 6.0f, KlangGruppe::Effekte, false},
    /* MpGedaempft      */ {nullptr, 0, "", 5, 0.64f, 6.0f, KlangGruppe::Effekte, false},
    /* SchrotGedaempft  */ {nullptr, 0, "", 3, 0.78f, 6.0f, KlangGruppe::Effekte, false},
    /* PistoleGedaempft */ {nullptr, 0, "", 4, 0.56f, 6.0f, KlangGruppe::Effekte, false},
    /* PumpeZurueck     */ {"pumpe_zurueck", 0, ".ogg", 2, 0.76f, 4.0f, KlangGruppe::Effekte, false},
    /* PumpeVor         */ {"pumpe_vor", 0, ".ogg", 2, 0.76f, 4.0f, KlangGruppe::Effekte, false},
    /* Patrone          */ {"patrone", 0, ".ogg", 3, 0.58f, 4.0f, KlangGruppe::Effekte, false},
    /* WaffeZiehen      */ {"waffe_ziehen", 0, ".ogg", 2, 0.58f, 4.0f, KlangGruppe::Effekte, false},
    /* NachladenPistole */ {"nachladen_pistole", 0, ".wav", 2, 0.54f, 4.0f, KlangGruppe::Effekte, false},
    // --- Sniper-Einschub ---
    /* SchussSniper     */ {"schuss_sniper", 2, ".wav", 3, 0.85f, 8.0f, KlangGruppe::Effekte, false},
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
    /* SchussDeagle     */ {"schuss_deagle", 3, ".wav", 4, 0.84f, 8.0f, KlangGruppe::Effekte, false},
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
    /* KopfschussKill   */ {"kopfschuss_kill", 2, ".wav", 3, 1.00f, 4.0f, KlangGruppe::Treffer, false},
    /* Serie            */ {"serie", 0, ".wav", 2, 0.72f, 4.0f, KlangGruppe::Treffer, false},
    /* Medaille         */ {"medaille", 0, ".wav", 4, 0.66f, 4.0f, KlangGruppe::Treffer, false},
    /* Herzschlag       */ {"herzschlag", 0, ".wav", 2, 0.82f, 4.0f, KlangGruppe::Menue, false},
    // --- M5c, Schritt 12: neue Klänge ---
    /* HitmarkerPanzer  */ {"hitmarker_panzer", 2, ".wav", 4, 0.74f, 4.0f, KlangGruppe::Treffer, false},
    /* LevelAufstieg    */ {"level_aufstieg", 0, ".wav", 2, 0.74f, 4.0f, KlangGruppe::Menue, false},
    /* MagazinKnapp     */ {"magazin_knapp", 2, ".wav", 3, 0.60f, 4.0f, KlangGruppe::Effekte, false},
    /* HuelseMessing    */ {"huelse_messing", 3, ".wav", 4, 0.50f, 4.0f, KlangGruppe::Effekte, false},
    /* HuelseSchrot     */ {"huelse_schrot", 2, ".wav", 3, 0.55f, 4.0f, KlangGruppe::Effekte, false},
    /* EinschlagMetall  */ {"einschlag_metall", 3, ".wav", 3, 0.68f, 7.0f, KlangGruppe::Effekte, true},
    /* EinschlagHolz    */ {"einschlag_holz", 3, ".wav", 3, 0.65f, 6.0f, KlangGruppe::Effekte, true},
    /* Querschlaeger    */ {"querschlaeger", 3, ".wav", 2, 0.56f, 9.0f, KlangGruppe::Effekte, true},
    /* KugelZisch       */ {"kugel_zisch", 3, ".wav", 3, 0.74f, 3.0f, KlangGruppe::Effekte, false},
    /* KoerperFall      */ {"koerper_fall", 3, ".wav", 3, 0.68f, 7.0f, KlangGruppe::Effekte, true},
    /* WaffeFall        */ {"waffe_fall", 2, ".wav", 3, 0.58f, 6.0f, KlangGruppe::Effekte, true},
    /* StoffSprint      */ {"stoff_sprint", 3, ".wav", 2, 0.34f, 4.0f, KlangGruppe::Effekte, false},
    /* Rutschen         */ {"rutschen", 2, ".wav", 2, 0.68f, 4.0f, KlangGruppe::Effekte, false},
    /* MenueKlick       */ {"menue_klick", 0, ".wav", 3, 0.52f, 4.0f, KlangGruppe::Menue, false},
    /* MenueHover       */ {"menue_hover", 0, ".wav", 2, 0.30f, 4.0f, KlangGruppe::Menue, false},
    /* DurchladenZurueck*/ {"durchladen_1", 0, ".wav", 2, 0.72f, 4.0f, KlangGruppe::Effekte, false},
    /* DurchladenVor    */ {"durchladen_2", 0, ".wav", 2, 0.74f, 4.0f, KlangGruppe::Effekte, false},
    /* AtemEin          */ {"atem_ein", 0, ".wav", 1, 0.55f, 4.0f, KlangGruppe::Effekte, false},
    /* AtemAus          */ {"atem_aus", 0, ".wav", 1, 0.65f, 4.0f, KlangGruppe::Effekte, false},
    // --- M5c, Schritt 13: musikalische Akzente & Gegner-Funk/Ausrüstung ---
    /* AkzentWelle      */ {"akzent_welle", 0, ".ogg", 1, 0.82f, 4.0f, KlangGruppe::Musik, false},
    /* AkzentEnde       */ {"akzent_ende", 0, ".ogg", 1, 0.86f, 4.0f, KlangGruppe::Musik, false},
    /* GegnerFunkKontakt*/ {"gegner_funk_kontakt", 7, ".wav", 2, 0.80f, 12.0f, KlangGruppe::Effekte, true},
    /* GegnerFunkGranate*/ {"gegner_funk_granate", 5, ".wav", 2, 0.92f, 15.0f, KlangGruppe::Effekte, true},
    /* GegnerFunkKampf  */ {"gegner_funk_kampf", 10, ".wav", 2, 0.78f, 12.0f, KlangGruppe::Effekte, true},
    /* GegnerAusruestung*/ {"gegner_ausruestung", 3, ".wav", 3, 0.36f, 5.5f, KlangGruppe::Effekte, true},
    /* GegnerSchmerz    */ {"gegner_schmerz", 8, ".wav", 3, 0.66f, 10.0f, KlangGruppe::Effekte, true},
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
    /* AltSchuss        */ {"alt_schuss", 0, ".wav", 2, 0.55f, 6.0f, KlangGruppe::Effekte, false},
    /* AltSchussMp      */ {"alt_schuss_mp", 0, ".wav", 2, 0.50f, 6.0f, KlangGruppe::Effekte, false},
    /* AltSchussSchrot  */ {"alt_schuss_schrot", 0, ".wav", 2, 0.75f, 6.0f, KlangGruppe::Effekte, false},
    /* AltSchussPistole */ {"alt_schuss_pistole", 0, ".wav", 2, 0.55f, 6.0f, KlangGruppe::Effekte, false},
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
    /* PyroFlamme       */ {"pyro_flamme", 0, ".wav", 4, 0.84f, 12.0f, KlangGruppe::Effekte, true},
    /* PyroTankExplosion*/ {"pyro_tank_explosion", 0, ".wav", 3, 1.00f, 24.0f, KlangGruppe::Effekte, true},
    /* PhantomTeleport  */ {"phantom_teleport", 0, ".wav", 3, 1.00f, 18.0f, KlangGruppe::Effekte, true},
    /* PhantomKatanaZieh*/ {"phantom_katana_ziehen", 0, ".wav", 3, 0.94f, 14.0f, KlangGruppe::Effekte, true},
    /* PhantomKatanaHieb*/ {"phantom_katana_hieb", 0, ".wav", 3, 0.96f, 14.0f, KlangGruppe::Effekte, true},
    /* SentryAufbau     */ {"sentry_aufbau", 0, ".wav", 3, 0.88f, 14.0f, KlangGruppe::Effekte, true},
    /* SentryZiel       */ {"sentry_ziel", 0, ".wav", 4, 0.88f, 18.0f, KlangGruppe::Effekte, false},
    /* SentrySchuss     */ {"sentry_schuss", 0, ".wav", 6, 0.82f, 16.0f, KlangGruppe::Effekte, true},
    /* DrohneExplosion  */ {"drohne_explosion", 0, ".wav", 3, 0.95f, 18.0f, KlangGruppe::Effekte, true},
    /* EmpExplosion     */ {"emp_explosion", 0, ".wav", 3, 0.96f, 20.0f, KlangGruppe::Effekte, true},
    // --- Spieler-Spezialwaffe M2 Flammenwerfer ---
    /* SchussFlammenw.  */ {"pyro_flamme", 0, ".wav", 6, 0.58f, 10.0f, KlangGruppe::Effekte, true},
    // --- Boss-Offensive Phase 2: Kommandant VEX (prozedural synthetisiert in ton_events.cpp) ---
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
    /* BossJuggernautKf */ {"boss_juggernaut_kampf", 1, ".wav", 1, 0.92f, 22.0f, KlangGruppe::Effekte, true},
    /* BossJuggernautHm */ {"boss_juggernaut_helm", 1, ".wav", 1, 0.98f, 26.0f, KlangGruppe::Effekte, true},
    /* BossJuggernautTd */ {"boss_juggernaut_tod", 1, ".wav", 1, 0.98f, 28.0f, KlangGruppe::Effekte, true},
    /* BossPyroSpawn    */ {"boss_pyro_spawn", 1, ".wav", 1, 0.96f, 24.0f, KlangGruppe::Effekte, true},
    /* BossPyroFlamme   */ {"boss_pyro_flamme", 1, ".wav", 1, 0.94f, 22.0f, KlangGruppe::Effekte, true},
    /* BossPyroGranate  */ {"boss_pyro_granate", 2, ".wav", 1, 0.96f, 24.0f, KlangGruppe::Effekte, true},
    /* BossPyroTank     */ {"boss_pyro_tank", 1, ".wav", 1, 1.00f, 28.0f, KlangGruppe::Effekte, true},
    /* BossPyroTod      */ {"boss_pyro_tod", 1, ".wav", 1, 0.96f, 26.0f, KlangGruppe::Effekte, true},
    /* BossPhantomSpawn */ {"boss_phantom_spawn", 1, ".wav", 1, 0.94f, 22.0f, KlangGruppe::Effekte, false},
    /* BossPhantomTelep */ {"boss_phantom_teleport", 2, ".wav", 1, 1.00f, 18.0f, KlangGruppe::Effekte, false},
    /* BossPhantomKat.  */ {"boss_phantom_katana", 1, ".wav", 1, 0.98f, 18.0f, KlangGruppe::Effekte, false},
    /* BossPhantomKampf */ {"boss_phantom_kampf", 1, ".wav", 1, 0.92f, 22.0f, KlangGruppe::Effekte, true},
    /* BossPhantomTod   */ {"boss_phantom_tod", 1, ".wav", 1, 0.96f, 24.0f, KlangGruppe::Effekte, false},
    /* BossTechnikerSp. */ {"boss_techniker_spawn", 1, ".wav", 1, 0.94f, 24.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerSn. */ {"boss_techniker_sentry", 1, ".wav", 1, 0.94f, 24.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerEmp */ {"boss_techniker_emp", 1, ".wav", 1, 0.96f, 26.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerDr. */ {"boss_techniker_drohne", 1, ".wav", 1, 1.00f, 28.0f, KlangGruppe::Effekte, true},
    /* BossTechnikerTod */ {"boss_techniker_tod", 1, ".wav", 1, 0.96f, 26.0f, KlangGruppe::Effekte, true},
    /* BossVexLandung   */ {"boss_vex_landung", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexLaser     */ {"boss_vex_laser", 1, ".wav", 1, 0.96f, 36.0f, KlangGruppe::Effekte, false},
    /* BossVexPhase2    */ {"boss_vex_phase2", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexRaketen   */ {"boss_vex_raketen", 1, ".wav", 1, 0.98f, 36.0f, KlangGruppe::Effekte, false},
    /* BossVexSchild    */ {"boss_vex_schild", 1, ".wav", 1, 0.96f, 36.0f, KlangGruppe::Effekte, false},
    /* BossVexStromausf */ {"boss_vex_stromausfall", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexPhase3    */ {"boss_vex_phase3", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexLeibw.    */ {"boss_vex_leibwaechter", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
    /* BossVexModul     */ {"boss_vex_modul", 1, ".wav", 1, 0.98f, 38.0f, KlangGruppe::Effekte, false},
    /* BossVexTod       */ {"boss_vex_tod", 1, ".wav", 1, 1.00f, 40.0f, KlangGruppe::Effekte, false},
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

// --- Im Code erzeugte Töne (samt alter M5a-Töne für den Vergleich in der Klangprobe) ---

struct Rauschen {
    unsigned int zustand = 12345u;
    float naechstes() {
        zustand = zustand * 1664525u + 1013904223u;
        return static_cast<float>((zustand >> 8) & 0xFFFFu) / 32768.0f - 1.0f;
    }
};

// Unbedingt stabiler Trapez-Bandpass (Cytomic ZDF SVF) für scharfe Keramik-/UI-Transienten.
struct Bandpass {
    double k = 1.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;
    double ic1eq = 0.0, ic2eq = 0.0;
    Bandpass(double hz, double q) {
        const double g = std::tan(3.141592653589793 * hz / RATE);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    double verarbeite(double v0) {
        const double v3 = v0 - ic2eq;
        const double v1 = a1 * ic1eq + a2 * v3;
        const double v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0 * v1 - ic1eq;
        ic2eq = 2.0 * v2 - ic2eq;
        return v1 * k; // 0 dB Spitzenverstärkung bei Resonanzfrequenz
    }
};

Aufnahme erzeuge(double dauer, const std::function<double(double)>& welle) {
    Aufnahme a;
    const int laenge = static_cast<int>(dauer * RATE);
    a.daten.resize(static_cast<std::size_t>(laenge));
    for (int i = 0; i < laenge; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double anstieg = t < 0.002 ? t / 0.002 : 1.0;
        const double ende = (dauer - t) < 0.004 ? (dauer - t) / 0.004 : 1.0;
        a.daten[static_cast<std::size_t>(i)] = static_cast<float>(welle(t) * anstieg * ende);
    }
    return a;
}

Aufnahme erzeugeKlang(Klang klang) {
    auto sinus = [](double hertz, double t) { return std::sin(ZWEI_PI * hertz * t); };
    Rauschen rauschen;
    switch (klang) {
    case Klang::Testton:
        return erzeuge(0.45, [&](double t) { return 0.55 * std::exp(-t * 9.0) * (sinus(880, t) + 0.35 * sinus(1760, t)); });
    case Klang::Hitmarker:
    case Klang::AltHitmarker:
        return erzeuge(0.055, [&](double t) {
            return 0.7 * std::exp(-t * 85.0) * (sinus(1900, t) + 0.5 * sinus(3100, t)) + 0.25 * std::exp(-t * 400.0) * rauschen.naechstes();
        });
    case Klang::Kopfschuss:
    case Klang::AltKopfschuss:
        return erzeuge(0.28, [&](double t) {
            return 0.6 * std::exp(-t * 16.0) * (sinus(2350, t) + 0.6 * sinus(3525, t) + 0.3 * sinus(4700, t));
        });
    case Klang::Kill:
    case Klang::AltKill:
        return erzeuge(0.36, [&](double t) {
            const double tief = std::exp(-t * 22.0) * sinus(190, t);
            const double hell = t > 0.045 ? std::exp(-(t - 0.045) * 11.0) * (sinus(1320, t) + 0.5 * sinus(1980, t)) : 0.0;
            return 0.75 * tief + 0.45 * hell;
        });
    case Klang::LeerKlick:
        return erzeuge(0.05, [&](double t) {
            return 0.6 * std::exp(-t * 160.0) * rauschen.naechstes() + 0.4 * std::exp(-t * 90.0) * sinus(2600, t);
        });
    case Klang::Tod:
        return erzeuge(0.9, [&](double t) { return 0.6 * std::exp(-t * 3.0) * sinus(140.0 - 60.0 * t, t); });
    case Klang::GranatAbschuss:
        return erzeuge(0.32, [&](double t) {
            return 0.85 * std::exp(-t * 15.0) * sinus(170.0 - 190.0 * t, t) + 0.30 * std::exp(-t * 70.0) * rauschen.naechstes();
        });
    case Klang::SchussGranatwerfer: {
        double tief = 0.0;
        return erzeuge(0.40, [&, tief](double t) mutable {
            const double r = rauschen.naechstes();
            tief += 0.14 * (r - tief);
            // Satter 40mm-Rohr-Thoomp + trockener Trommel-Schlag
            const double rohr = 0.92 * std::exp(-t * 11.5) * sinus(142.0 - 155.0 * std::min(t, 0.25), t);
            const double sub = 0.55 * std::exp(-t * 9.0) * sinus(68.0 - 30.0 * t, t);
            const double klick = 0.38 * std::exp(-t * 180.0) * sinus(1850.0, t);
            const double druck = 0.85 * std::exp(-t * 28.0) * tief;
            return std::tanh(1.25 * (rohr + sub + klick + druck));
        });
    }
    case Klang::Explosion: {
        double tief = 0.0, mittel = 0.0;
        return erzeuge(1.6, [&, tief, mittel](double t) mutable {
            const double r = rauschen.naechstes();
            tief += 0.035 * (r - tief);
            mittel += 0.25 * (r - mittel);
            const double knall = 0.9 * std::exp(-t * 28.0) * mittel;
            const double grollen = 3.2 * std::exp(-t * 3.4) * tief;
            const double druck = 0.8 * std::exp(-t * 6.0) * sinus(62.0 - 22.0 * t, t);
            return std::tanh(1.4 * (knall + grollen + druck));
        });
    }
    case Klang::Umschalten:
        return erzeuge(0.045, [&](double t) {
            return 0.5 * std::exp(-t * 220.0) * rauschen.naechstes() + 0.5 * std::exp(-t * 130.0) * sinus(3400, t);
        });
    case Klang::Wurf: {
        double tief = 0.0;
        return erzeuge(0.28, [&, tief](double t) mutable {
            tief += 0.18 * (rauschen.naechstes() - tief);
            const double huelle = std::sin(3.14159 * std::min(t / 0.28, 1.0));
            return 1.6 * huelle * huelle * tief;
        });
    }
    case Klang::Pfeifen:
        return erzeuge(3.2, [&](double t) {
            return 0.30 * std::exp(-t * 0.9) * (sinus(3550, t) + 0.25 * sinus(3570, t));
        });
    case Klang::RauchZischen: {
        double hell = 0.0;
        return erzeuge(2.6, [&, hell](double t) mutable {
            const double r = rauschen.naechstes();
            hell += 0.55 * (r - hell);
            const double huelle = std::min(t / 0.05, 1.0) * std::exp(-t * 0.7);
            return 0.45 * huelle * (r - hell);
        });
    }
    case Klang::WelleStart:
        return erzeuge(1.1, [&](double t) {
            const double eins = t < 0.45 ? std::exp(-t * 3.0) : 0.0;
            const double zwei = t > 0.5 ? std::exp(-(t - 0.5) * 3.0) : 0.0;
            return 0.5 * (eins * (sinus(196, t) + 0.5 * sinus(392, t)) + zwei * (sinus(147, t) + 0.5 * sinus(294, t)));
        });
    case Klang::WelleEnde:
        return erzeuge(1.0, [&](double t) {
            const double a = std::exp(-t * 4.0) * sinus(523, t);
            const double b = t > 0.12 ? std::exp(-(t - 0.12) * 4.0) * sinus(659, t) : 0.0;
            const double c = t > 0.24 ? std::exp(-(t - 0.24) * 3.0) * sinus(784, t) : 0.0;
            return 0.35 * (a + b + c);
        });
    case Klang::KopfschussKill:
    case Klang::AltKopfschussKill: {
        // Satter Sub-Bass-Punch + rasiermesserscharfer Crack + klarer metallischer Nachklang.
        Bandpass bpCrack(3200.0, 1.5);
        return erzeuge(0.56, [&, bpCrack](double t) mutable {
            const double sub = 1.05 * std::exp(-t * 14.0) * std::sin(ZWEI_PI * (72.0 * t - 36.0 * t * t));
            const double brust = 0.45 * std::exp(-t * 24.0) * sinus(155.0 - 45.0 * t, t);
            const double knack = 0.55 * std::exp(-t * 240.0) * bpCrack.verarbeite(rauschen.naechstes());
            const double metall = t > 0.022
                                      ? std::exp(-(t - 0.022) * 10.5) *
                                            (sinus(1520, t) + 0.60 * sinus(2280, t) + 0.35 * sinus(3800, t))
                                      : 0.0;
            return std::tanh(1.35 * (0.85 * sub + brust + knack)) * 0.68 + 0.28 * metall;
        });
    }
    case Klang::Serie:
    case Klang::AltSerie:
        return erzeuge(0.55, [&](double t) {
            const double a = std::exp(-t * 7.0) * (sinus(659, t) + 0.4 * sinus(1318, t) + 0.15 * sinus(1977, t));
            const double b = t > 0.075 ? std::exp(-(t - 0.075) * 6.0) * (sinus(880, t) + 0.4 * sinus(1760, t) + 0.15 * sinus(2640, t))
                                       : 0.0;
            return 0.42 * (a + b);
        });
    case Klang::Medaille:
    case Klang::AltMedaille:
        return erzeuge(0.5, [&](double t) {
            const double schwebung = 1.0 + 0.004 * std::sin(ZWEI_PI * 6.0 * t);
            const double a = std::exp(-t * 10.0) * (sinus(1568 * schwebung, t) + 0.5 * sinus(2349, t));
            const double b = t > 0.06 ? std::exp(-(t - 0.06) * 8.0) * (sinus(2093 * schwebung, t) + 0.4 * sinus(3136, t)) : 0.0;
            return 0.35 * (a + b);
        });
    case Klang::Herzschlag:
    case Klang::AltHerzschlag:
        return erzeuge(0.5, [&](double t) {
            auto schlag = [&](double s, double staerke) {
                if (s < 0.0) return 0.0;
                const double huelle = std::exp(-s * 26.0) * std::min(s / 0.006, 1.0);
                return staerke * huelle * (sinus(52, s) + 0.45 * sinus(104, s) + 0.12 * sinus(156, s));
            };
            return 0.9 * (schlag(t, 1.0) + schlag(t - 0.21, 0.75));
        });
    case Klang::Entdeckt:
        return erzeuge(0.18, [&](double t) {
            const double eins = std::exp(-t * 60.0) * sinus(1400, t);
            const double zwei = t > 0.09 ? std::exp(-(t - 0.09) * 60.0) * sinus(1700, t) : 0.0;
            return 0.5 * (eins + zwei);
        });
    case Klang::BomberSchrei: {
        // Synthetischer Kampf-Schrei („AAAAAAAA!“): raue Stimmband-Welle mit „A“-Formanten & Vibrato.
        // Wird automatisch ersetzt, sobald assets/sounds/bomber_schrei.wav (oder _1.wav / .ogg) vorliegt!
        double f1 = 0.0, f2 = 0.0, phase = 0.0;
        return erzeuge(1.35, [&, f1, f2, phase](double t) mutable {
            const double env = std::min(t / 0.06, 1.0) * std::min((1.35 - t) / 0.14, 1.0);
            const double freq = 260.0 + 135.0 * std::sin(std::min(t / 0.9, 1.0) * 1.6) + 14.0 * std::sin(ZWEI_PI * 7.2 * t);
            phase += freq / RATE;
            const double saw = 2.0 * (phase - std::floor(phase)) - 1.0;
            const double stimme = saw + 0.35 * rauschen.naechstes();
            // Zwei einfache Resonanz-Bänder für Vokal „A“ (ca. 780 Hz und 1240 Hz)
            const double a = std::sin(ZWEI_PI * 780.0 * t) * 0.45 + std::sin(ZWEI_PI * 1240.0 * t) * 0.30;
            f1 += 0.12 * (stimme * (0.55 + 0.45 * a) - f1);
            f2 += 0.28 * (stimme - f2);
            return 0.78 * env * std::tanh(2.1 * (0.65 * f1 + 0.35 * (f2 - f1)));
        });
    }
    case Klang::BomberRuf: {
        // Synthetischer 3-Silben-Kampfruf („FOR OUR LEADER!“ Kadenz).
        // Wird automatisch ersetzt, sobald assets/sounds/bomber_ruf.wav (oder _1.wav / .ogg) vorliegt!
        double lp = 0.0, phase = 0.0;
        return erzeuge(1.10, [&, lp, phase](double t) mutable {
            auto silbe = [&](double start, double dauer, double f0, double f1) {
                if (t < start || t > start + dauer) return 0.0;
                const double u = (t - start) / dauer;
                const double env = std::sin(3.14159265 * u);
                const double freq = f0 + (f1 - f0) * u;
                phase += freq / RATE;
                const double saw = 2.0 * (phase - std::floor(phase)) - 1.0;
                return env * (saw + 0.30 * rauschen.naechstes());
            };
            const double roh = silbe(0.02, 0.20, 210.0, 250.0) + silbe(0.26, 0.18, 225.0, 270.0) +
                               silbe(0.48, 0.24, 310.0, 285.0) + silbe(0.74, 0.30, 270.0, 220.0);
            lp += 0.18 * (roh - lp);
            return 0.78 * std::tanh(2.0 * lp);
        });
    }
    case Klang::BomberPiep:
        // Drei schnelle, steigende C4-Zünder-Pieptöne (0,42 s bis zur Detonation)
        return erzeuge(0.42, [&](double t) {
            auto piep = [&](double start, double hz) {
                const double u = t - start;
                if (u < 0.0 || u > 0.075) return 0.0;
                const double env = std::min(u / 0.004, 1.0) * std::min((0.075 - u) / 0.008, 1.0);
                return env * (0.75 * sinus(hz, u) + 0.25 * sinus(hz * 2.0, u));
            };
            return 0.85 * (piep(0.00, 2750.0) + piep(0.13, 3050.0) + piep(0.26, 3450.0));
        });
    case Klang::SchussArmbrust: {
        // Straffes Sehnen-Surren + mechanischer Auslöseklick + leises Bolzen-Zischen (komplett lautlos für Gegner).
        double zisch = 0.0;
        return erzeuge(0.24, [&, zisch](double t) mutable {
            const double r = rauschen.naechstes();
            zisch += 0.35 * (r - zisch);
            const double klick = 0.36 * std::exp(-t * 220.0) * sinus(2600.0, t);
            const double sehne = 0.42 * std::exp(-t * 22.0) * (sinus(215.0 + 45.0 * std::exp(-t * 40.0), t) +
                                                               0.45 * sinus(430.0, t));
            const double zug = 0.28 * std::exp(-t * 18.0) * (r - zisch);
            return klick + sehne + zug;
        });
    }
    case Klang::JuggernautSchritt: {
        // Tiefer seismischer Boden-Stampf + schwerer Stahlplatten-Klank + kurzer Hydraulik-Nachhall.
        double lp = 0.0, bp = 0.0;
        return erzeuge(0.42, [&, lp, bp](double t) mutable {
            const double r = rauschen.naechstes();
            lp += 0.06 * (r - lp);
            bp += 0.22 * (r - bp);
            // Seismischer Sub-Bass-Schlag (46 Hz -> 25 Hz)
            const double sub = 1.15 * std::exp(-t * 9.5) * std::sin(ZWEI_PI * (46.0 * t - 26.0 * t * t));
            // Schwerer Stahlstiefel-Aufprall + hallender Metallklang
            const double metall =
                std::exp(-t * 16.0) * (0.42 * sinus(178.0, t) + 0.30 * sinus(312.0, t) + 0.20 * sinus(548.0, t) + 0.12 * sinus(890.0, t));
            // Knirschender Beton + schweres Panzerungs-Rasseln
            const double knirsch = 0.70 * std::exp(-t * 28.0) * lp + 0.28 * std::exp(-t * 18.0) * (bp - lp);
            // Nachschwingendes Servo-Klacken nach 45 ms
            const double nach = t > 0.045 ? 0.32 * std::exp(-(t - 0.045) * 26.0) * (sinus(240.0, t) + 0.45 * sinus(610.0, t)) : 0.0;
            return 0.86 * std::tanh(1.35 * (sub + metall + knirsch + nach));
        });
    }
    case Klang::JuggernautAnlauf: {
        // Unverwechselbares Warnsignal + beschleunigendes Rotary-Minigun-Hochdrehen (0,72 s).
        double motorPhase = 0.0, klickPhase = 0.0, lp = 0.0;
        return erzeuge(0.72, [&, motorPhase, klickPhase, lp](double t) mutable {
            const double u = std::clamp(t / 0.72, 0.0, 1.0);
            const double r = rauschen.naechstes();
            lp += 0.18 * (r - lp);
            // 1. Tiefer, bedrohlicher Industrie-Warnstoß zu Beginn (0..0,40 s)
            const double hornEnv = std::min(t / 0.03, 1.0) * std::exp(-std::max(t - 0.12, 0.0) * 6.5);
            const double horn =
                hornEnv * (0.55 * sinus(78.0, t) + 0.45 * sinus(82.5, t) + 0.32 * sinus(156.0, t) + 0.22 * sinus(234.0, t));
            // 2. Elektrischer Rotary-Antrieb: pfeift bedrohlich hoch von 135 Hz auf 660 Hz
            const double motorHz = 135.0 + 525.0 * u * u;
            motorPhase += motorHz / RATE;
            const double saw = 2.0 * (motorPhase - std::floor(motorPhase)) - 1.0;
            const double motorEnv = std::min(t / 0.05, 1.0) * (0.45 + 0.55 * u);
            const double motor = motorEnv * (0.42 * std::sin(ZWEI_PI * motorPhase) + 0.22 * saw);
            // 3. Beschleunigendes mechanisches Lauf-Rattern (10 Hz -> 42 Hz)
            const double klickHz = 10.0 + 32.0 * u * u;
            klickPhase += klickHz / RATE;
            const double fr = klickPhase - std::floor(klickPhase);
            const double rattern = (fr < 0.18 ? std::exp(-fr * 22.0) : 0.0) * (0.35 + 0.45 * u) *
                                   (0.65 * sinus(1250.0 + 700.0 * u, t) + 0.35 * (r - lp));
            return 0.84 * std::tanh(1.45 * (horn + motor + rattern));
        });
    }
    case Klang::JuggernautHorn: {
        // Tiefes, Gänsehaut erzeugendes Boss-Kriegshorn beim Auftauchen / ersten Sichtkontakt (1,35 s).
        double lp = 0.0;
        return erzeuge(1.35, [&, lp](double t) mutable {
            const double r = rauschen.naechstes();
            lp += 0.05 * (r - lp);
            const double env = std::min(t / 0.10, 1.0) * std::exp(-std::max(t - 0.55, 0.0) * 2.6);
            // Leichter bedrohlicher Abfall der Grundfrequenz + düstere Halbton-/Tritonus-Reibung
            const double f0 = 56.0 - 4.5 * std::min(t / 1.35, 1.0);
            const double grund = 0.85 * sinus(f0, t) + 0.60 * sinus(f0 * 2.0, t) + 0.42 * sinus(f0 * 2.06, t) +
                                 0.35 * sinus(f0 * 3.0, t) + 0.22 * sinus(f0 * 4.01, t);
            const double blech = 0.24 * sinus(f0 * 5.0, t) * (0.7 + 0.3 * sinus(6.5, t));
            return 0.86 * env * std::tanh(1.85 * (grund + blech + 0.30 * lp));
        });
    }
    case Klang::JuggernautSchuss: {
        // Wuchtiger, dröhnender Rotary-Minigun-Schussdruck mit metallischem Lauf-Klack.
        double lp = 0.0;
        return erzeuge(0.19, [&, lp](double t) mutable {
            const double r = rauschen.naechstes();
            lp += 0.16 * (r - lp);
            const double punch = 1.05 * std::exp(-t * 24.0) * std::sin(ZWEI_PI * (78.0 * t - 42.0 * t * t));
            const double rohr = 0.52 * std::exp(-t * 36.0) * sinus(195.0, t);
            const double knall = 0.85 * std::exp(-t * 48.0) * lp + 0.45 * std::exp(-t * 140.0) * (r - lp);
            const double klack = 0.26 * std::exp(-t * 110.0) * sinus(1620.0, t);
            return 0.84 * std::tanh(1.40 * (punch + rohr + knall + klack));
        });
    }
    case Klang::PanzerungBruch: {
        // Unverwechselbarer Plattenbruch („alle Platten gebrochen“):
        // 1) rasiermesserscharfer Keramik-/Verbundstoff-CRACK-Transient (2–6,5 kHz),
        // 2) satter Tiefmitten-Brustschlag (~140–230 Hz),
        // 3) 4 gestaffelte spröde Splitter-Brüche (24/56/96/146 ms) + feines Scherben-Knistern,
        // 4) kurzer metallisch-keramischer Nachklang, der sich klar durch Schüsse & Explosionen schneidet.
        Aufnahme a;
        constexpr double DAUER = 0.54;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpSnap(3600.0, 1.3);
        Bandpass bpShatter(5600.0, 1.6);
        Bandpass bpCrunch(1750.0, 1.2);
        Bandpass bpDebris(4500.0, 2.2);
        Rauschen debrisRauschen{987654321u};
        double thudPhase = 0.0, subPhase = 0.0, hollowPhase = 0.0;
        double splitterRest = 0.0;
        float spitze = 0.0f;

        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.0004 ? t / 0.0004 : 1.0;
            const double ende = (DAUER - t) < 0.025 ? (DAUER - t) / 0.025 : 1.0;

            const double r = rauschen.naechstes();
            const double rDebris = debrisRauschen.naechstes();
            const double sSnap = bpSnap.verarbeite(r);
            const double sShatter = bpShatter.verarbeite(r);
            const double sCrunch = bpCrunch.verarbeite(r);

            // 1. Rasiermesserscharfer Haupt-CRACK-Transient (0..28 ms)
            const double crackSnap = std::exp(-t * 145.0) * (1.45 * sSnap + 1.25 * sShatter + 0.55 * r);
            const double microClick =
                std::exp(-t * 520.0) * (0.90 * sinus(4200.0, t) + 0.65 * sinus(2650.0, t) + 0.80 * r);
            const double crunchBody = std::exp(-t * 48.0) * 1.15 * sCrunch;

            // 2. Satter Tiefmitten-Brustschlag (integrierte Phase: 230 -> 115 Hz & 150 -> 78 Hz)
            const double thudHz = 115.0 + 115.0 * std::exp(-t * 38.0);
            thudPhase += thudHz / RATE;
            const double thud = 1.08 * std::exp(-t * 22.0) * std::sin(ZWEI_PI * thudPhase);

            const double subHz = 78.0 + 72.0 * std::exp(-t * 24.0);
            subPhase += subHz / RATE;
            const double sub = 0.56 * std::exp(-t * 14.0) * std::sin(ZWEI_PI * subPhase);

            // 3. Gestaffelte spröde Keramik-Splitter-Kaskade (24, 56, 96, 146 ms)
            auto bruch = [&](double start, double abfall, double f1, double f2, double f3, double gewicht) {
                const double u = t - start;
                if (u < 0.0) return 0.0;
                const double on = u < 0.0006 ? u / 0.0006 : 1.0;
                const double krach = std::exp(-u * abfall * 1.35) * (0.95 * sShatter + 0.80 * sSnap);
                const double scherbe =
                    std::exp(-u * abfall) * (0.42 * sinus(f1, u) + 0.34 * sinus(f2, u) + 0.24 * sinus(f3, u));
                return gewicht * on * (krach + scherbe);
            };
            const double kaskade = bruch(0.024, 92.0, 2920.0, 4410.0, 6180.0, 0.88) +
                                   bruch(0.056, 68.0, 2240.0, 3580.0, 5340.0, 0.96) +
                                   bruch(0.096, 54.0, 3180.0, 4890.0, 6720.0, 0.72) +
                                   bruch(0.146, 42.0, 2680.0, 4120.0, 5880.0, 0.44);

            // Feine vereinzelte Keramik-Splitter (körnige Mikrorisse zwischen 12 und 320 ms)
            const double impuls = (t > 0.012 && t < 0.34 && std::fabs(rDebris) > 0.965) ? rDebris * 3.2 : 0.0;
            splitterRest = splitterRest * 0.92 + impuls;
            const double splitter =
                t > 0.012 ? std::exp(-(t - 0.012) * 11.5) * 0.65 * bpDebris.verarbeite(splitterRest) : 0.0;

            // 4. Kurzer metallisch-keramischer Nachklang + „Panzerung weg“-Abfall
            const double ring = 0.34 * std::exp(-t * 15.0) * sinus(1640.0, t) +
                                0.28 * std::exp(-t * 18.0) * sinus(2510.0, t) +
                                0.22 * std::exp(-t * 22.0) * sinus(3820.0, t) +
                                0.14 * std::exp(-t * 28.0) * sinus(5460.0, t);
            double hohl = 0.0;
            if (t > 0.018) {
                const double u = t - 0.018;
                const double hohlHz = 126.0 + 70.0 * std::exp(-u * 18.0);
                hollowPhase += hohlHz / RATE;
                hohl = 0.26 * std::exp(-u * 15.0) * std::sin(ZWEI_PI * hollowPhase);
            }

            const double summe = crackSnap + microClick + crunchBody + thud + sub + kaskade + splitter + ring + hohl;
            const float wert = static_cast<float>(std::tanh(1.45 * summe) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.94f / spitze;
        }
        return a;
    }
    case Klang::WellenCountdown: {
        // Ruhiger, präziser taktischer Uhr-/Radar-Impuls für die Sekunden 5 und 4 vor Wellenstart (D5 = 587 Hz).
        Aufnahme a;
        constexpr double DAUER = 0.13;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpKlick(2400.0, 2.2);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.0008 ? t / 0.0008 : 1.0;
            const double ende = (DAUER - t) < 0.012 ? (DAUER - t) / 0.012 : 1.0;
            const double klick = 0.42 * std::exp(-t * 260.0) * bpKlick.verarbeite(rauschen.naechstes());
            const double puls = 0.74 * std::exp(-t * 28.0) * sinus(587.33, t) +
                                0.22 * std::exp(-t * 48.0) * sinus(1174.66, t);
            const float wert = static_cast<float>(std::tanh(1.15 * (klick + puls)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.82f / spitze;
        }
        return a;
    }
    case Klang::WellenCountdownDringend: {
        // Schärferer, höherer taktischer Countdown-Tick für 3, 2, 1 (G5 = 784 Hz, passend zum G3-D3-Wellenstart-Horn).
        Aufnahme a;
        constexpr double DAUER = 0.17;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpKlick(3400.0, 2.4);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.0005 ? t / 0.0005 : 1.0;
            const double ende = (DAUER - t) < 0.015 ? (DAUER - t) / 0.015 : 1.0;
            const double bp = bpKlick.verarbeite(rauschen.naechstes());
            const double klick1 = 0.50 * std::exp(-t * 280.0) * bp;
            const double klick2 = t > 0.018 ? 0.18 * std::exp(-(t - 0.018) * 320.0) * bp : 0.0;
            const double kern = 0.78 * std::exp(-t * 20.0) * sinus(783.99, t) +
                                0.34 * std::exp(-t * 32.0) * sinus(1567.98, t) +
                                0.14 * std::exp(-t * 48.0) * sinus(2351.97, t) +
                                0.22 * std::exp(-t * 36.0) * sinus(392.00, t);
            const float wert = static_cast<float>(std::tanh(1.20 * (klick1 + klick2 + kern)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.88f / spitze;
        }
        return a;
    }
    case Klang::WerkbankOeffnen: {
        // Dezentes taktisches Werkbank-Einrasten: kurzes mattes Tisch-Aufsetzen + feiner mechanischer Rast-Klick.
        Aufnahme a;
        constexpr double DAUER = 0.23;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpReib(920.0, 1.3);
        Bandpass bpRast(2350.0, 2.6);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.004 ? t / 0.004 : 1.0;
            const double ende = (DAUER - t) < 0.025 ? (DAUER - t) / 0.025 : 1.0;
            // Sanftes, dumpfes Tisch-/Gummimatten-Geräusch am Anfang
            const double fTisch = 105.0 - 32.0 * std::min(t / 0.09, 1.0);
            const double tisch = 0.48 * std::exp(-t * 28.0) * sinus(fTisch, t) +
                                 0.18 * std::exp(-t * 42.0) * sinus(195.0, t);
            const double gleit = 0.26 * std::exp(-t * 24.0) * bpReib.verarbeite(rauschen.naechstes());
            // Feines mechanisches Einrasten nach ~78 ms (zwei eng liegende Impulse, leicht ansteigend)
            double rast = 0.0;
            if (t >= 0.078) {
                const double tr = t - 0.078;
                const double rEnv = std::exp(-tr * 195.0);
                rast += 0.56 * rEnv * bpRast.verarbeite(rauschen.naechstes());
                rast += 0.24 * std::exp(-tr * 82.0) * sinus(1420.0, tr);
            }
            if (t >= 0.104) {
                const double tr2 = t - 0.104;
                rast += 0.30 * std::exp(-tr2 * 220.0) * bpRast.verarbeite(rauschen.naechstes());
                rast += 0.18 * std::exp(-tr2 * 64.0) * sinus(1860.0, tr2);
            }
            const float wert = static_cast<float>(std::tanh(1.05 * (tisch + gleit + rast)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.72f / spitze;
        }
        return a;
    }
    case Klang::WerkbankSchliessen: {
        // Dezentes Lösen / Zurücktreten vom Taktik-Tisch: weicher Abwärts-Klick + gedämpfter Tisch-Ausklang.
        Aufnahme a;
        constexpr double DAUER = 0.19;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpLoes(1850.0, 2.3);
        Bandpass bpMatt(760.0, 1.4);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.003 ? t / 0.003 : 1.0;
            const double ende = (DAUER - t) < 0.025 ? (DAUER - t) / 0.025 : 1.0;
            // Kurzes sanftes Entriegeln am Anfang
            const double klick = 0.44 * std::exp(-t * 210.0) * bpLoes.verarbeite(rauschen.naechstes()) +
                                 0.20 * std::exp(-t * 95.0) * sinus(1320.0, t);
            // Weiches Absetzen nach ~48 ms (leicht tiefer)
            double absetzen = 0.0;
            if (t >= 0.045) {
                const double ts = t - 0.045;
                const double fBoden = 86.0 - 26.0 * std::min(ts / 0.09, 1.0);
                absetzen = 0.46 * std::exp(-ts * 30.0) * sinus(fBoden, ts) +
                           0.20 * std::exp(-ts * 32.0) * bpMatt.verarbeite(rauschen.naechstes());
            }
            const float wert = static_cast<float>(std::tanh(1.05 * (klick + absetzen)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.68f / spitze;
        }
        return a;
    }
    default: {
        TonPcm pcm;
        if (erzeugeTrackKlangAusruestung(klang, pcm) || erzeugeTrackKlangEvents(klang, pcm) ||
            erzeugeTrackKlangKoopPing(klang, pcm) ||
            // Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien
            erzeugeTrackKlangFeldNeu(klang, pcm) || erzeugeTrackKlangKsLuftschlag(klang, pcm) ||
            erzeugeTrackKlangKsGeschuetz(klang, pcm) || erzeugeTrackKlangKsJuggernaut(klang, pcm)) {
            Aufnahme a;
            a.kanaele = pcm.kanaele > 0 ? pcm.kanaele : 1;
            a.daten = std::move(pcm.daten);
            return a;
        }
        return Aufnahme{};
    }
    }
}

// Errechnet aus einem normalen Schuss den Schuss mit Schalldämpfer.
Aufnahme daempfe(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t laenge = std::min<std::size_t>(schuss.daten.size() / kanaele, static_cast<std::size_t>(0.42 * RATE));
    a.daten.resize(laenge * kanaele);
    const float anteil = 1.0f - std::exp(-6.2831853f * 1500.0f / RATE);
    Rauschen rauschen;
    float spitze = 0.0f;
    for (std::size_t k = 0; k < kanaele; ++k) {
        float stufe1 = 0.0f, stufe2 = 0.0f, zischen = 0.0f;
        for (std::size_t i = 0; i < laenge; ++i) {
            const float t = static_cast<float>(i) / RATE;
            stufe1 += anteil * (schuss.daten[i * kanaele + k] - stufe1);
            stufe2 += anteil * (stufe1 - stufe2);
            const float r = rauschen.naechstes();
            zischen += 0.5f * (r - zischen);
            const float huelle = std::exp(-t * 11.0f) * (t > 0.36f ? (0.42f - t) / 0.06f : 1.0f);
            const float wert = stufe2 * huelle + 0.05f * (r - zischen) * std::exp(-t * 55.0f);
            a.daten[i * kanaele + k] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.8f / spitze;
    }
    return a;
}

// Errechnet aus einer Gewehr-Aufnahme einen tieferen, wuchtigeren LMG-Schuss (M249).
Aufnahme vertiefeLmg(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t quellFrames = schuss.daten.size() / kanaele;
    if (quellFrames == 0) return a;
    constexpr double FAKTOR = 0.82; // tiefer und voller als M4A1
    const std::size_t zielFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(quellFrames) / FAKTOR),
                                                         static_cast<std::size_t>(0.75 * RATE));
    a.daten.resize(zielFrames * kanaele);
    float spitze = 0.0f;
    for (std::size_t i = 0; i < zielFrames; ++i) {
        const double q = static_cast<double>(i) * FAKTOR;
        const std::size_t j = std::min(static_cast<std::size_t>(q), quellFrames - 1);
        const std::size_t j1 = std::min(j + 1, quellFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float druck = static_cast<float>(0.22 * std::exp(-t * 22.0) * std::sin(ZWEI_PI * (92.0 - 28.0 * t) * t));
        for (std::size_t k = 0; k < kanaele; ++k) {
            const float x = schuss.daten[j * kanaele + k] * (1.0f - f) + schuss.daten[j1 * kanaele + k] * f;
            const float y = std::tanh(1.20f * (x + druck));
            a.daten[i * kanaele + k] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.90f / spitze;
    }
    return a;
}

// Errechnet aus einer Gewehr-Aufnahme einen knackigen, druckvollen 7,62-mm-DMR-Schuss (SKS).
Aufnahme formeDmr(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t quellFrames = schuss.daten.size() / kanaele;
    if (quellFrames == 0) return a;
    constexpr double FAKTOR = 0.88; // etwas tiefer & voller als 5,56 mm, straffer als LMG
    const std::size_t zielFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(quellFrames) / FAKTOR),
                                                         static_cast<std::size_t>(0.68 * RATE));
    a.daten.resize(zielFrames * kanaele);
    float spitze = 0.0f;
    for (std::size_t i = 0; i < zielFrames; ++i) {
        const double q = static_cast<double>(i) * FAKTOR;
        const std::size_t j = std::min(static_cast<std::size_t>(q), quellFrames - 1);
        const std::size_t j1 = std::min(j + 1, quellFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float druck = static_cast<float>(0.26 * std::exp(-t * 28.0) * std::sin(ZWEI_PI * (125.0 - 40.0 * t) * t));
        const float knack = static_cast<float>(0.16 * std::exp(-t * 140.0) * std::sin(ZWEI_PI * 1650.0 * t));
        for (std::size_t k = 0; k < kanaele; ++k) {
            const float x = schuss.daten[j * kanaele + k] * (1.0f - f) + schuss.daten[j1 * kanaele + k] * f;
            const float y = std::tanh(1.24f * (x + druck + knack));
            a.daten[i * kanaele + k] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.90f / spitze;
    }
    return a;
}

// Errechnet aus einer Gewehr-Aufnahme den engen, leisen Integralschalldämpfer der AS VAL (9x39 mm Unterschall).
Aufnahme formeVal(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t laenge = std::min<std::size_t>(schuss.daten.size() / kanaele, static_cast<std::size_t>(0.26 * RATE));
    a.daten.resize(laenge * kanaele);
    const float anteil = 1.0f - std::exp(-6.2831853f * 1150.0f / RATE);
    Rauschen rauschen;
    float spitze = 0.0f;
    for (std::size_t k = 0; k < kanaele; ++k) {
        float stufe1 = 0.0f, stufe2 = 0.0f, zischen = 0.0f;
        for (std::size_t i = 0; i < laenge; ++i) {
            const float t = static_cast<float>(i) / RATE;
            stufe1 += anteil * (schuss.daten[i * kanaele + k] - stufe1);
            stufe2 += anteil * (stufe1 - stufe2);
            const float r = rauschen.naechstes();
            zischen += 0.45f * (r - zischen);
            const float huelle = std::exp(-t * 18.0f) * (t > 0.21f ? (0.26f - t) / 0.05f : 1.0f);
            // Trockener Verschluss-Klack + enges Unterschall-Zischen (charakteristisch für AS VAL / VSS)
            const float verschluss =
                static_cast<float>(0.18 * std::exp(-t * 190.0) * std::sin(ZWEI_PI * 2450.0 * t) +
                                   0.10 * std::exp(-std::max(t - 0.018f, 0.0f) * 210.0) * (t > 0.018f ? 1.0 : 0.0) *
                                       std::sin(ZWEI_PI * 1920.0 * t));
            const float wert = stufe2 * huelle * 0.90f + 0.08f * (r - zischen) * std::exp(-t * 65.0f) + verschluss;
            a.daten[i * kanaele + k] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.80f / spitze;
    }
    return a;
}

// Formt aus einer vorhandenen Aufnahme einen wuchtigen, tiefen oder hochfrequenten Waffenschuss (6er-Paket).
Aufnahme formeSchussVariante(const Aufnahme& schuss, double faktor, double maxDauer, float druckFreq, float druckStark,
                             float knackFreq, float knackStark, float drive) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t quellFrames = schuss.daten.size() / kanaele;
    if (quellFrames == 0) return a;
    const std::size_t zielFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(quellFrames) / faktor),
                                                         static_cast<std::size_t>(maxDauer * RATE));
    a.daten.resize(zielFrames * kanaele);
    float spitze = 0.0f;
    for (std::size_t i = 0; i < zielFrames; ++i) {
        const double q = static_cast<double>(i) * faktor;
        const std::size_t j = std::min(static_cast<std::size_t>(q), quellFrames - 1);
        const std::size_t j1 = std::min(j + 1, quellFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float druck =
            druckStark * static_cast<float>(std::exp(-t * 24.0) * std::sin(ZWEI_PI * (druckFreq - 35.0 * t) * t));
        const float knack = knackStark * static_cast<float>(std::exp(-t * 165.0) * std::sin(ZWEI_PI * knackFreq * t));
        for (std::size_t k = 0; k < kanaele; ++k) {
            const float x = schuss.daten[j * kanaele + k] * (1.0f - f) + schuss.daten[j1 * kanaele + k] * f;
            const float y = std::tanh(drive * (x + druck + knack));
            a.daten[i * kanaele + k] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.90f / spitze;
    }
    return a;
}

// Verleiht dem geladenen Kopfschuss-Kill-Sample einen extra knackigen Sub-Bass-Druck & metallischen Glanz (Sniper-Feeling).
void verstaerkeKopfschussKill(Aufnahme& a) {
    const std::size_t kanaele = static_cast<std::size_t>(std::max(a.kanaele, 1));
    const std::size_t frames = a.daten.size() / kanaele;
    if (frames == 0) return;
    Bandpass bpSnap(3400.0, 1.6);
    Rauschen rauschen{424242u};
    float spitze = 0.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double anstieg = t < 0.0012 ? t / 0.0012 : 1.0;
        const double sub = 0.32 * anstieg * std::exp(-t * 17.0) * std::sin(ZWEI_PI * (68.0 * t - 32.0 * t * t));
        const double snap = 0.18 * std::exp(-t * 260.0) * bpSnap.verarbeite(rauschen.naechstes());
        const double ping =
            t > 0.012 ? 0.14 * std::exp(-(t - 0.012) * 18.0) *
                            (std::sin(ZWEI_PI * 2640.0 * t) + 0.55 * std::sin(ZWEI_PI * 3960.0 * t))
                      : 0.0;
        const float zusatz = static_cast<float>(sub + snap + ping);
        for (std::size_t c = 0; c < kanaele; ++c) {
            const float y = std::tanh(1.12f * (a.daten[i * kanaele + c] + zusatz));
            a.daten[i * kanaele + c] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.94f) {
        const float skal = 0.94f / spitze;
        for (float& wert : a.daten) wert *= skal;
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
    // weltKlar  --bus0(1.0)--> gesundheitVerteiler --bus0/bus1(tiefpass)--> gruppenMesser[Effekte] --\
    //           --bus1(hall)--> hallKnoten --> hallMesser --> gesundheitVerteiler                     \
    // weltDumpf --> dumpfVerteiler --bus0(1.0)--> gesundheitVerteiler                                  +--> begrenzer --> Ausgang
    //                              --bus1(max(hall,0.28))--> hallKnoten                               /
    // Treffer / Musik / Menue ------------------------------------------> gruppenMesser[...] --------/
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
            ma_format_f32, static_cast<ma_uint32>(aufnahme.kanaele), aufnahme.laenge(), aufnahme.daten.data(), nullptr);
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
            // Optionale eigene Sprachaufnahmen (z. B. bomber_schrei.wav / bomber_schrei_1.wav / .ogg):
            // Sind keine Dateien vorhanden, greift lautlos die erzeugte Fassung (ohne fehlende Dateien zu melden).
            if (!soundOrdner.empty()) {
                const char* basis = static_cast<Klang>(k) == Klang::BomberSchrei ? "bomber_schrei" : "bomber_ruf";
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
        const char* umgebungDateien[3] = {"umgebung_wind.ogg", "umgebung_industrie.ogg", "umgebung_halle.ogg"};
        int umgebungOk = 0;
        for (int i = 0; i < 3; ++i) {
            if (ladeStrom(innen_->umgebung[i], umgebungDateien[i], weltZiel, 0.28f)) ++umgebungOk;
        }
        innen_->umgebungBereit = umgebungOk == 3;

        ma_node* musikZiel = innen_->gruppenBereit
                                 ? static_cast<ma_node*>(&innen_->gruppenMesser[static_cast<int>(KlangGruppe::Musik)].basis)
                                 : masterEingang;
        innen_->musikBereit = ladeStrom(innen_->musik, "musik_menue.ogg", musikZiel, 0.50f);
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
