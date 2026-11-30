// Spieler-Profil (30.11.2026): die Profilkarte und die Profil-Seite (Profilbild, Banner, Skin, Accessoires).
// Gehört zur Klasse Menue (menue.h); liegt in einer eigenen Datei wie die anderen Menü-Seiten.
#include "darstellung/menue.h"

#include "darstellung/menue_hilfe.h"
#include "darstellung/profil_grafik.h"
#include "darstellung/profil_karte.h"
#include "darstellung/stil.h"
#include "darstellung/symbole.h"
#include "darstellung/text.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr ImGuiWindowFlags VOLLFLAECHE = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

constexpr int REITER_ANZAHL = 4;
// Die Farben des Standard-Skins „Spezialeinheit“ in der Reihenfolge der palette in fortschritt.toml
// (Helm, Oberkörper, Hüfte, Oberarm, Unterarm, Oberschenkel, Unterschenkel, Weste, Taschen, Rucksack, Ausrüstung).
constexpr unsigned int STANDARD_PALETTE[11] = {0x1E3D5C, 0x284B6E, 0x222B36, 0x314254, 0x3A4E62, 0x25303C,
                                               0x1E2630, 0x5D4530, 0x463424, 0x3C352B, 0x1D1E21};

ProfilArt artVonReiter(int reiter) {
    switch (reiter) {
    case 0: return ProfilArt::Bild;
    case 1: return ProfilArt::Banner;
    case 2: return ProfilArt::Skin;
    default: return ProfilArt::Accessoire;
    }
}

const char* reiterName(int reiter) {
    switch (reiter) {
    case 0: return T("profil.reiter_bild", "PROFILBILD");
    case 1: return T("profil.reiter_banner", "BANNER");
    case 2: return T("profil.reiter_skin", "SKIN");
    default: return T("profil.reiter_accessoires", "ACCESSOIRES");
    }
}

const char* slotName(int slot) {
    switch (slot) {
    case 0: return T("profil.slot_kopf", "KOPF");
    case 1: return T("profil.slot_gesicht", "GESICHT");
    default: return T("profil.slot_ruecken", "RÜCKEN");
    }
}

// Name des Standard-Teils (leere Kennung) je Reiter.
const char* standardName(int reiter) {
    switch (reiter) {
    case 0: return T("profil.standard_bild", "Rekrut");
    case 1: return T("profil.standard_banner", "Dienstgrau");
    case 2: return T("profil.standard_skin", "Spezialeinheit");
    default: return T("profil.keins", "Keins");
    }
}

std::string bossName(int gegner) {
    switch (static_cast<GegnerTyp>(gegner)) {
    case GegnerTyp::Juggernaut: return T("profil.boss_juggernaut", "Juggernaut");
    case GegnerTyp::Pyromane: return T("profil.boss_pyromane", "Pyromane");
    case GegnerTyp::Phantom: return T("profil.boss_phantom", "Phantom");
    case GegnerTyp::Techniker: return T("profil.boss_techniker", "Techniker");
    case GegnerTyp::KommandantVex: return T("profil.boss_vex", "Kommandant VEX");
    default: return T("profil.boss", "Boss");
    }
}

// Wofür es das Teil gibt, z. B. „Spielerlevel 9“ oder „3× Kommandant VEX besiegen“.
std::string bedingungText(const ProfilTeilWerte& p) {
    const std::string n = tausender(p.anzahl);
    switch (p.bedingung) {
    case ProfilBedingung::Frei: return T("profil.bed_frei", "Von Anfang an frei");
    case ProfilBedingung::Spielerlevel: return Tf("profil.bed_level", "Spielerlevel {0}", {n});
    case ProfilBedingung::Kills: return Tf("profil.bed_kills", "{0} Kills", {n});
    case ProfilBedingung::Kopfschuesse: return Tf("profil.bed_kopf", "{0} Kopfschuss-Kills", {n});
    case ProfilBedingung::BesteWelle: return Tf("profil.bed_welle", "Welle {0} erreichen", {n});
    case ProfilBedingung::Runden: return Tf("profil.bed_runden", "{0} Runden spielen", {n});
    case ProfilBedingung::SpielzeitStunden: return Tf("profil.bed_spielzeit", "{0} Stunden spielen", {n});
    case ProfilBedingung::Medaille:
        return Tf("profil.bed_medaille", "{0}× Medaille „{1}“",
                  {n, p.medaille >= 0 && p.medaille < MEDAILLEN_ANZAHL ? Tw(medaillenName(static_cast<Medaille>(p.medaille))) : "?"});
    case ProfilBedingung::BossSieg: return Tf("profil.bed_boss", "{0}× {1} besiegen", {n, bossName(p.gegner)});
    case ProfilBedingung::WellenBossSiege: return Tf("profil.bed_wellenbosse", "{0} Wellen-Bosse besiegen", {n});
    case ProfilBedingung::HardcoreWelle: return Tf("profil.bed_hardcore", "Hardcore: Welle {0} erreichen", {n});
    case ProfilBedingung::Wiederbelebungen: return Tf("profil.bed_revive", "{0} Mitspieler aufheben", {n});
    }
    return {};
}

// Das Feld der Auswahl, das zu dieser Art (und bei Accessoires zu diesem Platz) gehört.
std::string& feldVon(Aussehen& a, ProfilArt art, int slot) {
    switch (art) {
    case ProfilArt::Bild: return a.bild;
    case ProfilArt::Banner: return a.banner;
    case ProfilArt::Skin: return a.skin;
    case ProfilArt::Accessoire: break;
    }
    return slot == 0 ? a.kopf : (slot == 1 ? a.gesicht : a.ruecken);
}

void textMitSchatten(ImDrawList* d, ImFont* schrift, float groesse, ImVec2 ort, ImU32 farbe, const char* text) {
    const float alpha = static_cast<float>((farbe >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    d->AddText(schrift, groesse, ImVec2(ort.x + 1.0f, ort.y + 1.5f), IM_COL32(0, 0, 0, static_cast<int>(190.0f * alpha)), text);
    d->AddText(schrift, groesse, ort, farbe, text);
}

// Kleine Figur aus Rechtecken in den Farben eines Skins (Kachel im Reiter „Skin“).
void zeichneSkinFigur(ImDrawList* d, ImVec2 a, ImVec2 b, const unsigned int* palette, unsigned int band, float helligkeit) {
    const float h = b.y - a.y;
    const float e = h / 10.0f; // die Figur ist 10 Einheiten hoch
    const float mx = 0.5f * (a.x + b.x);
    auto teil = [&](float x0, float y0, float x1, float y1, unsigned int rgb) {
        const float f = helligkeit;
        const int r = static_cast<int>(std::clamp(static_cast<float>((rgb >> 16) & 0xFF) * f, 0.0f, 255.0f));
        const int g = static_cast<int>(std::clamp(static_cast<float>((rgb >> 8) & 0xFF) * f, 0.0f, 255.0f));
        const int bl = static_cast<int>(std::clamp(static_cast<float>(rgb & 0xFF) * f, 0.0f, 255.0f));
        d->AddRectFilled(ImVec2(std::round(mx + x0 * e), std::round(a.y + y0 * e)), ImVec2(std::round(mx + x1 * e), std::round(a.y + y1 * e)),
                         IM_COL32(r, g, bl, static_cast<int>(255.0f * ImGui::GetStyle().Alpha)));
    };
    teil(-0.75f, 0.9f, 0.75f, 2.3f, 0xC99B77);   // Gesicht
    teil(-0.95f, 0.2f, 0.95f, 1.2f, palette[0]);  // Helm
    teil(-0.75f, 1.2f, 0.75f, 1.45f, band);       // Freund-Band in der Farbe des Skins
    teil(-2.35f, 2.5f, -1.45f, 4.6f, palette[3]); // Oberarme
    teil(1.45f, 2.5f, 2.35f, 4.6f, palette[3]);
    teil(-2.35f, 4.6f, -1.45f, 6.2f, palette[4]); // Unterarme
    teil(1.45f, 4.6f, 2.35f, 6.2f, palette[4]);
    teil(-2.4f, 5.8f, -1.4f, 6.4f, palette[10]);  // Handschuhe
    teil(1.4f, 5.8f, 2.4f, 6.4f, palette[10]);
    teil(-1.45f, 2.4f, 1.45f, 5.4f, palette[1]);  // Oberkörper
    teil(-1.55f, 2.7f, 1.55f, 5.0f, palette[7]);  // Weste
    teil(-1.05f, 4.1f, -0.45f, 4.9f, palette[8]); // Taschen
    teil(-0.30f, 4.1f, 0.30f, 4.9f, palette[8]);
    teil(0.45f, 4.1f, 1.05f, 4.9f, palette[8]);
    teil(-1.45f, 5.4f, 1.45f, 6.1f, palette[2]);  // Hüfte
    teil(-1.40f, 6.1f, -0.15f, 8.0f, palette[5]); // Oberschenkel
    teil(0.15f, 6.1f, 1.40f, 8.0f, palette[5]);
    teil(-1.35f, 8.0f, -0.20f, 9.5f, palette[6]); // Unterschenkel
    teil(0.20f, 8.0f, 1.35f, 9.5f, palette[6]);
    teil(-1.45f, 9.3f, -0.10f, 10.0f, palette[10]); // Stiefel
    teil(0.10f, 9.3f, 1.45f, 10.0f, palette[10]);
}

// Dasselbe für einen weiblichen Skin (figur = "weiblich"): lange Haare mit Zopf, schmale Taille, schlankere
// Arme und Beine – passend zur Figur in darstellung/szenenbild_spieler.cpp.
void zeichneSkinFigurWeiblich(ImDrawList* d, ImVec2 a, ImVec2 b, const unsigned int* palette, unsigned int band, unsigned int haar,
                              float helligkeit) {
    const float e = (b.y - a.y) / 10.0f; // die Figur ist 10 Einheiten hoch
    const float mx = 0.5f * (a.x + b.x);
    auto teil = [&](float x0, float y0, float x1, float y1, unsigned int rgb) {
        const int r = static_cast<int>(std::clamp(static_cast<float>((rgb >> 16) & 0xFF) * helligkeit, 0.0f, 255.0f));
        const int g = static_cast<int>(std::clamp(static_cast<float>((rgb >> 8) & 0xFF) * helligkeit, 0.0f, 255.0f));
        const int bl = static_cast<int>(std::clamp(static_cast<float>(rgb & 0xFF) * helligkeit, 0.0f, 255.0f));
        d->AddRectFilled(ImVec2(std::round(mx + x0 * e), std::round(a.y + y0 * e)), ImVec2(std::round(mx + x1 * e), std::round(a.y + y1 * e)),
                         IM_COL32(r, g, bl, static_cast<int>(255.0f * ImGui::GetStyle().Alpha)));
    };
    teil(-1.20f, 0.9f, 1.20f, 3.1f, haar);         // Haare bis auf die Schultern
    teil(1.20f, 1.25f, 1.85f, 3.3f, haar);         // Zopf
    teil(1.20f, 1.25f, 1.50f, 1.6f, palette[7]);   // Haargummi
    teil(-0.75f, 0.9f, 0.75f, 2.3f, 0xC99B77);    // Gesicht
    teil(-0.95f, 0.2f, 0.95f, 1.2f, palette[0]);   // Helm
    teil(-0.75f, 1.2f, 0.75f, 1.45f, band);        // Freund-Band in der Farbe des Skins
    teil(-2.05f, 2.5f, -1.30f, 4.6f, palette[3]);  // Oberarme
    teil(1.30f, 2.5f, 2.05f, 4.6f, palette[3]);
    teil(-2.05f, 4.6f, -1.30f, 6.2f, palette[4]);  // Unterarme
    teil(1.30f, 4.6f, 2.05f, 6.2f, palette[4]);
    teil(-2.10f, 5.8f, -1.25f, 6.4f, palette[10]); // Handschuhe
    teil(1.25f, 5.8f, 2.10f, 6.4f, palette[10]);
    teil(-1.30f, 2.4f, 1.30f, 4.3f, palette[1]);   // Brustkorb
    teil(-0.90f, 4.3f, 0.90f, 5.4f, palette[1]);   // Taille
    teil(-1.40f, 2.7f, 1.40f, 4.3f, palette[7]);   // kurze Weste
    teil(-1.00f, 3.6f, -0.45f, 4.3f, palette[8]);  // Taschen
    teil(-0.28f, 3.6f, 0.28f, 4.3f, palette[8]);
    teil(0.45f, 3.6f, 1.00f, 4.3f, palette[8]);
    teil(-0.95f, 5.1f, 0.95f, 5.4f, palette[10]);  // Gürtel
    teil(-1.30f, 5.4f, 1.30f, 6.1f, palette[2]);   // Hüfte
    teil(-1.25f, 6.1f, -0.15f, 8.0f, palette[5]);  // Oberschenkel
    teil(0.15f, 6.1f, 1.25f, 8.0f, palette[5]);
    teil(-1.15f, 8.0f, -0.22f, 9.5f, palette[6]);  // Unterschenkel
    teil(0.22f, 8.0f, 1.15f, 9.5f, palette[6]);
    teil(-1.25f, 9.3f, -0.12f, 10.0f, palette[10]); // Stiefel
    teil(0.12f, 9.3f, 1.25f, 10.0f, palette[10]);
}

} // namespace

// ---------------------------------------------------------------------------
// Profilkarte
// ---------------------------------------------------------------------------

float profilKarteHoehe(float mass) {
    return std::round(112.0f * mass);
}

void zeichneProfilKarte(ImDrawList* d, ImVec2 a, ImVec2 b, const ProfilKarte& karte, float hervorhebung) {
    if (!d || !karte.werte) return;
    const Stil& s = stil();
    const float m = s.mass;
    const float hoehe = b.y - a.y;
    const float alpha = ImGui::GetStyle().Alpha;

    // Banner füllt die Karte; links dunkler (dort steht der Text), unten ein wenig dunkler für Tiefe.
    menueProfilBanner(d, *karte.werte, karte.aussehen.banner, karte.texturen, a.x, a.y, b.x, b.y);
    const ImU32 linksDunkel = IM_COL32(6, 8, 11, static_cast<int>(170.0f * alpha));
    const ImU32 rechtsDunkel = IM_COL32(6, 8, 11, static_cast<int>(40.0f * alpha));
    d->AddRectFilledMultiColor(a, b, linksDunkel, rechtsDunkel, rechtsDunkel, linksDunkel);
    d->AddRectFilledMultiColor(ImVec2(a.x, a.y + 0.55f * hoehe), b, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                               IM_COL32(0, 0, 0, static_cast<int>(110.0f * alpha)), IM_COL32(0, 0, 0, static_cast<int>(110.0f * alpha)));

    // Profilbild links, mit Level-Plakette unten rechts am Bild.
    const float rand = std::round(0.125f * hoehe);
    const float bildG = hoehe - 2.0f * rand;
    menueProfilBild(d, *karte.werte, karte.aussehen.bild, a.x + rand, a.y + rand, bildG);
    if (karte.level > 0) {
        const std::string lv = std::to_string(karte.level);
        const float g = std::max(11.0f, s.schrift * 0.74f);
        const ImVec2 tm = s.fett->CalcTextSizeA(g, 10000.0f, 0.0f, lv.c_str());
        const float pb = std::max(tm.x + 10.0f * m, 1.5f * g), ph = g + 4.0f * m;
        const ImVec2 pa(a.x + rand + bildG - pb + 5.0f * m, a.y + rand + bildG - ph + 5.0f * m);
        d->AddRectFilled(pa, ImVec2(pa.x + pb, pa.y + ph), stilFarbe(s.akzent));
        d->AddText(s.fett, g, ImVec2(std::round(pa.x + 0.5f * (pb - tm.x)), std::round(pa.y + 0.5f * (ph - tm.y))),
                   IM_COL32(20, 16, 10, static_cast<int>(255.0f * alpha)), lv.c_str());
    }

    // Name und Status.
    const float tx = a.x + rand + bildG + std::round(16.0f * m);
    const float nameG = std::round(std::min(s.schrift * 1.32f, 0.27f * hoehe));
    const float statusG = s.schrift * 0.86f;
    const float blockH = nameG + 8.0f * m + statusG;
    const float ty = std::round(a.y + 0.5f * (hoehe - blockH));
    d->PushClipRect(ImVec2(tx, a.y), ImVec2(b.x - karte.rechtsFrei - 8.0f * m, b.y), true);
    textMitSchatten(d, s.fett, nameG, ImVec2(tx, ty), stilFarbe(s.text), karte.name.c_str());
    const float r = std::round(4.0f * m);
    const float sy = ty + nameG + 8.0f * m;
    d->AddCircleFilled(ImVec2(tx + r, sy + 0.5f * statusG + 1.0f), r, stilFarbe(karte.statusGut ? s.gut : s.blass));
    textMitSchatten(d, s.normal, statusG, ImVec2(tx + 2.0f * r + 7.0f * m, sy), stilFarbe(s.text, 0.86f), karte.status.c_str());
    d->PopClipRect();

    // Rahmen: dünn; mit der Maus darüber in der Akzentfarbe.
    const float t = std::clamp(hervorhebung, 0.0f, 1.0f);
    const ImVec4 rahmen(s.linie.x + (s.akzent.x - s.linie.x) * t, s.linie.y + (s.akzent.y - s.linie.y) * t,
                        s.linie.z + (s.akzent.z - s.linie.z) * t, 1.0f);
    d->AddRect(a, b, stilFarbe(rahmen), 0.0f, 0, std::max(1.0f, std::round((1.0f + t) * m)));
}

// ---------------------------------------------------------------------------
// Profil-Seite
// ---------------------------------------------------------------------------

void Menue::oeffneProfil(int reiter) {
    profilReiter_ = std::clamp(reiter, 0, REITER_ANZAHL - 1);
    profilVorschauAn_ = false;
    profilVorschauId_.clear();
}

Aussehen Menue::profilAnsicht(const Aussehen& auswahl) const {
    Aussehen a = auswahl;
    if (profilVorschauAn_) feldVon(a, static_cast<ProfilArt>(profilVorschauArt_), profilVorschauSlot_) = profilVorschauId_;
    return a;
}

ProfilMenueErgebnis Menue::zeichneProfil(const ProfilMenueDaten& daten) {
    ProfilMenueErgebnis ergebnis;
    if (!bereit_ || !daten.werte || !daten.aussehen) return ergebnis;
    const Stil& s = stil();
    const float m = s.mass;
    const Werte& werte = *daten.werte;
    Aussehen& auswahl = *daten.aussehen;
    static const Fortschritt leererStand;
    const Fortschritt& stand = daten.fortschritt ? *daten.fortschritt : leererStand;
    const bool allesFrei = daten.fortschritt == nullptr;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 bild = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(bild);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##profil_voll", nullptr, VOLLFLAECHE);
    ImGui::PopStyleVar(2);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
    const float einblenden = stilWeich(ImGui::GetID("einblenden"), 1.0f, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);

    // Links abdunkeln (dort stehen die Kacheln); rechts bleibt die Werkstatt mit der Figur zu sehen.
    const ImU32 dunkel = IM_COL32(4, 6, 9, static_cast<int>(232.0f * einblenden));
    const ImU32 klar = IM_COL32(4, 6, 9, 0);
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + 0.50f * bild.x, vp->Pos.y + bild.y), dunkel);
    d->AddRectFilledMultiColor(ImVec2(vp->Pos.x + 0.50f * bild.x, vp->Pos.y), ImVec2(vp->Pos.x + 0.74f * bild.x, vp->Pos.y + bild.y),
                               dunkel, klar, klar, dunkel);

    const float links = std::round(vp->Pos.x + 0.062f * bild.x);
    const float oben = std::round(vp->Pos.y + 0.070f * bild.y);
    const float spalteB = std::round(std::min(1010.0f * m, 0.56f * bild.x));

    // --- Kopfzeile ---
    const float titelG = std::round(44.0f * m);
    d->AddText(s.fett, titelG, ImVec2(links, oben), stilFarbe(s.text), T("profil.titel", "PROFIL"));
    const float strichY = oben + titelG * 1.04f;
    d->AddRectFilled(ImVec2(links, strichY), ImVec2(links + 86.0f * m, strichY + std::round(4.0f * m)), stilFarbe(s.akzent));

    // --- Reiter ---
    profilReiter_ = std::clamp(profilReiter_, 0, REITER_ANZAHL - 1);
    profilSlot_ = std::clamp(profilSlot_, 0, PROFIL_SLOTS - 1);
    const float reiterY = strichY + std::round(20.0f * m);
    const float reiterH = std::round(42.0f * m);
    const float luecke = std::round(8.0f * m);
    const float reiterB = std::floor((spalteB - static_cast<float>(REITER_ANZAHL - 1) * luecke) / static_cast<float>(REITER_ANZAHL));
    auto hatNeues = [&](ProfilArt art, int slot) {
        for (const ProfilTeilWerte& p : werte.fortschritt.profilTeile) {
            if (p.art != art || (slot >= 0 && static_cast<int>(p.slot) != slot)) continue;
            if (istNeu(stand, neuSchluesselProfil(p.id))) return true;
        }
        return false;
    };
    for (int r = 0; r < REITER_ANZAHL; ++r) {
        const ImVec2 ra(links + static_cast<float>(r) * (reiterB + luecke), reiterY);
        const ImVec2 rb(ra.x + reiterB, ra.y + reiterH);
        ImGui::SetCursorScreenPos(ra);
        ImGui::PushID(r);
        const bool klick = ImGui::InvisibleButton("##profil_reiter", ImVec2(reiterB, reiterH));
        const bool aktiv = profilReiter_ == r;
        const bool ueber = ImGui::IsItemHovered();
        const float t = stilWeich(ImGui::GetItemID(), aktiv ? 1.0f : (ueber ? 0.45f : 0.0f));
        const ImVec4 bg = aktiv ? ImVec4(s.flaeche.x + (s.akzent.x - s.flaeche.x) * 0.18f, s.flaeche.y + (s.akzent.y - s.flaeche.y) * 0.18f,
                                         s.flaeche.z + (s.akzent.z - s.flaeche.z) * 0.18f, 0.96f)
                                : ImVec4(s.flaeche.x, s.flaeche.y, s.flaeche.z, 0.65f + 0.25f * t);
        d->AddRectFilled(ra, rb, stilFarbe(bg));
        if (t > 0.01f) d->AddRectFilled(ImVec2(ra.x, rb.y - std::round(3.0f * m)), rb, stilFarbe(s.akzent, aktiv ? 1.0f : 0.55f * t));
        const char* name = reiterName(r);
        const ImVec2 tm = s.fett->CalcTextSizeA(s.schrift * 0.96f, 10000.0f, 0.0f, name);
        d->AddText(s.fett, s.schrift * 0.96f, ImVec2(std::round(ra.x + 0.5f * (reiterB - tm.x)), std::round(ra.y + 0.5f * (reiterH - tm.y))),
                   stilFarbe(aktiv ? s.akzentHell : (ueber ? s.text : s.blass)), name);
        if (!aktiv && hatNeues(artVonReiter(r), -1)) {
            d->AddCircleFilled(ImVec2(rb.x - 12.0f * m, ra.y + 12.0f * m), std::round(4.5f * m), stilFarbe(s.akzent));
        }
        if (klick) {
            profilReiter_ = r;
            profilVorschauAn_ = false;
        }
        ImGui::PopID();
    }
    const ProfilArt art = artVonReiter(profilReiter_);

    // --- Accessoires: Platz wählen (Kopf, Gesicht, Rücken) ---
    float rasterY = reiterY + reiterH + std::round(14.0f * m);
    if (art == ProfilArt::Accessoire) {
        const float pillH = std::round(34.0f * m);
        const float pillB = std::round(150.0f * m);
        for (int sl = 0; sl < PROFIL_SLOTS; ++sl) {
            const ImVec2 pa(links + static_cast<float>(sl) * (pillB + luecke), rasterY);
            const ImVec2 pb(pa.x + pillB, pa.y + pillH);
            ImGui::SetCursorScreenPos(pa);
            ImGui::PushID(100 + sl);
            const bool klick = ImGui::InvisibleButton("##profil_slot", ImVec2(pillB, pillH));
            const bool aktiv = profilSlot_ == sl;
            const bool ueber = ImGui::IsItemHovered();
            d->AddRectFilled(pa, pb, stilFarbe(s.flaeche, aktiv ? 0.95f : (ueber ? 0.80f : 0.55f)));
            d->AddRect(pa, pb, stilFarbe(aktiv ? s.akzent : s.linie), 0.0f, 0, std::max(1.0f, m));
            const char* name = slotName(sl);
            const ImVec2 tm = s.fett->CalcTextSizeA(s.schrift * 0.86f, 10000.0f, 0.0f, name);
            d->AddText(s.fett, s.schrift * 0.86f, ImVec2(std::round(pa.x + 0.5f * (pillB - tm.x)), std::round(pa.y + 0.5f * (pillH - tm.y))),
                       stilFarbe(aktiv ? s.akzentHell : (ueber ? s.text : s.blass)), name);
            if (!aktiv && hatNeues(ProfilArt::Accessoire, sl)) {
                d->AddCircleFilled(ImVec2(pb.x - 10.0f * m, pa.y + 10.0f * m), std::round(4.0f * m), stilFarbe(s.akzent));
            }
            if (klick) {
                profilSlot_ = sl;
                profilVorschauAn_ = false;
            }
            ImGui::PopID();
        }
        rasterY += pillH + std::round(12.0f * m);
    }
    const int slot = art == ProfilArt::Accessoire ? profilSlot_ : 0;

    // --- Kacheln ---
    const float fussH = std::round(72.0f * m);
    const float rasterH = std::max(120.0f * m, vp->Pos.y + bild.y - std::round(0.045f * bild.y) - fussH - rasterY);
    const int spalten = art == ProfilArt::Banner ? 3 : (art == ProfilArt::Bild ? 5 : 4);
    const float rollB = std::round(16.0f * m);
    const float kB = std::floor((spalteB - rollB - static_cast<float>(spalten - 1) * luecke) / static_cast<float>(spalten));
    const float kRand = std::round(10.0f * m);
    const float vorschauB = kB - 2.0f * kRand;
    const float vorschauH = art == ProfilArt::Banner ? std::round(vorschauB / 3.6f)
                                                    : (art == ProfilArt::Bild ? std::min(vorschauB, std::round(118.0f * m)) : std::round(104.0f * m));
    const float nameG = s.schrift * 0.92f, kleinG = s.schrift * 0.76f;
    const float kH = kRand + vorschauH + std::round(8.0f * m) + nameG + std::round(4.0f * m) + kleinG + std::round(9.0f * m) +
                     std::round(4.0f * m) + kRand;

    // Die Teile dieses Reiters: zuerst das Standard-Teil (leere Kennung), dann der Katalog in der Reihenfolge der Datei.
    std::vector<const ProfilTeilWerte*> teile{nullptr};
    for (const ProfilTeilWerte& p : werte.fortschritt.profilTeile) {
        if (p.art != art) continue;
        if (art == ProfilArt::Accessoire && static_cast<int>(p.slot) != slot) continue;
        teile.push_back(&p);
    }
    std::string& feld = feldVon(auswahl, art, slot);
    if (profilVorschauAn_ && (profilVorschauArt_ != static_cast<int>(art) || profilVorschauSlot_ != slot)) profilVorschauAn_ = false;

    ImGui::SetCursorScreenPos(ImVec2(links, rasterY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(luecke, luecke));
    ImGui::BeginChild("##profil_raster", ImVec2(spalteB, rasterH), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* kd = ImGui::GetWindowDrawList();
    for (std::size_t i = 0; i < teile.size(); ++i) {
        const ProfilTeilWerte* p = teile[i];
        const std::string id = p ? p->id : std::string();
        const ProfilSperre sperre = allesFrei ? ProfilSperre{} : profilTeilStand(werte, stand, id);
        const bool frei = sperre.frei;
        const bool angelegt = feld == id;
        const bool angesehen = profilVorschauAn_ && profilVorschauId_ == id && !angelegt;
        const float hell = frei ? 1.0f : 0.42f;

        if (i % static_cast<std::size_t>(spalten) != 0) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 ka = ImGui::GetCursorScreenPos();
        const ImVec2 kb(ka.x + kB, ka.y + kH);
        const bool klick = ImGui::InvisibleButton("##profil_kachel", ImVec2(kB, kH));
        const bool ueber = ImGui::IsItemHovered();
        const float t = stilWeich(ImGui::GetItemID(), ueber ? 1.0f : 0.0f);
        kd->AddRectFilled(ka, kb, stilFarbe(s.flaeche, 0.62f + 0.22f * t));
        kd->AddRect(ka, kb, stilFarbe(angelegt ? s.akzent : (angesehen ? s.akzentHell : s.linie), angelegt ? 1.0f : (angesehen ? 0.8f : 0.55f + 0.45f * t)),
                    0.0f, 0, std::max(1.0f, std::round((angelegt ? 2.0f : 1.0f) * m)));

        // Vorschau oben in der Kachel.
        const ImVec2 va(ka.x + kRand, ka.y + kRand);
        const ImVec2 vb(va.x + vorschauB, va.y + vorschauH);
        if (art == ProfilArt::Bild) {
            menueProfilBild(kd, werte, id, std::round(va.x + 0.5f * (vorschauB - vorschauH)), va.y, vorschauH, hell);
        } else if (art == ProfilArt::Banner) {
            menueProfilBanner(kd, werte, id, daten.texturen, va.x, va.y, vb.x, vb.y, 0.0f, hell);
            kd->AddRect(va, vb, stilFarbe(s.linie, 0.8f));
        } else if (art == ProfilArt::Skin) {
            unsigned int palette[11];
            for (int c = 0; c < 11; ++c) {
                palette[c] = p && p->palette.size() > static_cast<std::size_t>(c) ? p->palette[static_cast<std::size_t>(c)] : STANDARD_PALETTE[c];
            }
            kd->AddRectFilled(va, vb, IM_COL32(12, 15, 20, static_cast<int>(200.0f * einblenden)));
            if (p && p->weiblich) {
                zeichneSkinFigurWeiblich(kd, ImVec2(va.x, va.y + 4.0f * m), ImVec2(vb.x, vb.y - 4.0f * m), palette, p->band, p->haar, hell);
            } else {
                zeichneSkinFigur(kd, ImVec2(va.x, va.y + 4.0f * m), ImVec2(vb.x, vb.y - 4.0f * m), palette, p ? p->band : 0x52C8FFu, hell);
            }
        } else {
            // Accessoire: eigenes Symbol profil_<id>.svg, sonst eine Farbscheibe mit dem Anfangsbuchstaben.
            kd->AddRectFilled(va, vb, IM_COL32(12, 15, 20, static_cast<int>(200.0f * einblenden)));
            const ImVec2 mitte(0.5f * (va.x + vb.x), 0.5f * (va.y + vb.y));
            const unsigned int farbe = p ? p->farbe : 0x5A6470u;
            const std::string symbol = "profil_" + id;
            if (p && symbole().gibt(symbol)) {
                menueSymbolMitte(kd, symbol.c_str(), mitte.x, mitte.y, 0.72f * vorschauH, rgbZuImU32(farbe, hell * einblenden));
            } else if (p) {
                kd->AddCircleFilled(mitte, 0.34f * vorschauH, rgbZuImU32(farbe, 0.85f * hell * einblenden));
                kd->AddCircle(mitte, 0.34f * vorschauH, IM_COL32(255, 255, 255, static_cast<int>(60.0f * einblenden)), 0, std::max(1.0f, m));
            } else {
                menueSymbolMitte(kd, "kreuz", mitte.x, mitte.y, 0.36f * vorschauH, stilFarbe(s.blass, 0.8f));
            }
        }
        if (!frei) menueSymbolMitte(kd, "schloss", 0.5f * (va.x + vb.x), 0.5f * (va.y + vb.y), std::round(30.0f * m), stilFarbe(s.text, 0.92f));
        if (angelegt) {
            const float hg = std::round(22.0f * m);
            kd->AddRectFilled(ImVec2(kb.x - hg - 4.0f * m, ka.y + 4.0f * m), ImVec2(kb.x - 4.0f * m, ka.y + 4.0f * m + hg), stilFarbe(s.akzent));
            menueSymbolMitte(kd, "haken", kb.x - 4.0f * m - 0.5f * hg, ka.y + 4.0f * m + 0.5f * hg, 0.66f * hg,
                             IM_COL32(20, 16, 10, static_cast<int>(255.0f * einblenden)));
        }
        const std::string neuKey = neuSchluesselProfil(id);
        const bool neu = p && frei && istNeu(stand, neuKey);
        if (neu) {
            const float nh = 0.62f * s.schrift;
            const float nb = symbole().breite("neu", 0.62f * nh) + 0.5f * nh;
            kd->AddRectFilled(ImVec2(ka.x + 6.0f * m, ka.y + 6.0f * m), ImVec2(ka.x + 6.0f * m + nb, ka.y + 6.0f * m + nh), stilFarbe(s.akzent), 0.22f * nh);
            menueSymbolBei(kd, "neu", ka.x + 6.0f * m + 0.25f * nh, ka.y + 6.0f * m + 0.19f * nh, 0.62f * nh,
                           IM_COL32(20, 16, 10, static_cast<int>(255.0f * einblenden)));
            if (ueber) ergebnis.gesehen.push_back(neuKey);
        }

        // Name, darunter Status oder Bedingung, bei gesperrten Teilen ein Fortschrittsbalken.
        float ty = vb.y + std::round(8.0f * m);
        const std::string name = p ? Tw(p->name) : std::string(standardName(profilReiter_));
        kd->PushClipRect(ImVec2(ka.x + kRand, ty), ImVec2(kb.x - kRand, kb.y), true);
        kd->AddText(s.fett, nameG, ImVec2(ka.x + kRand, ty), stilFarbe(frei ? s.text : s.blass), name.c_str());
        ty += nameG + std::round(4.0f * m);
        std::string zeile2;
        ImVec4 farbe2 = s.blass;
        if (angelegt) {
            zeile2 = T("profil.ausgeruestet", "Ausgerüstet");
            farbe2 = s.akzentHell;
        } else if (frei) {
            zeile2 = p ? bedingungText(*p) : std::string(T("profil.bed_frei", "Von Anfang an frei"));
        } else if (p) {
            zeile2 = bedingungText(*p);
        }
        kd->AddText(s.normal, kleinG, ImVec2(ka.x + kRand, ty), stilFarbe(farbe2), zeile2.c_str());
        kd->PopClipRect();
        ty += kleinG + std::round(9.0f * m);
        if (!frei && sperre.ziel > 0) {
            menueBalken(kd, ImVec2(ka.x + kRand, ty), vorschauB, std::round(4.0f * m),
                        static_cast<float>(sperre.stand) / static_cast<float>(sperre.ziel), stilFarbe(s.akzent, 0.9f));
            if (ueber) {
                ImGui::SetTooltip("%s", Tf("profil.stand", "{0} von {1}", {tausender(sperre.stand), tausender(sperre.ziel)}).c_str());
            }
        }

        if (klick) {
            if (frei) {
                if (feld != id) {
                    feld = id;
                    ergebnis.geaendert = true;
                }
                profilVorschauAn_ = false;
            } else {
                // Gesperrt: nur ansehen (Karte und Figur zeigen es, bis man etwas anderes wählt).
                profilVorschauAn_ = true;
                profilVorschauArt_ = static_cast<int>(art);
                profilVorschauSlot_ = slot;
                profilVorschauId_ = id;
            }
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    // --- Rechts unten: die Karte, so wie sie im Hauptmenü und bei Mitspielern erscheint (oben rechts steht hier
    // der Kopf der Figur – Hüte und Brillen sollen frei zu sehen sein) ---
    const float karteUnten = vp->Pos.y + bild.y - std::round(0.045f * bild.y);
    const float karteOben = karteUnten - profilKarteHoehe(m);
    {
        const float breite = std::round(430.0f * m);
        const ImVec2 ka(vp->Pos.x + bild.x - std::round(0.062f * bild.x) - breite, karteOben);
        const ImVec2 kb(ka.x + breite, karteUnten);
        ProfilKarte karte;
        karte.werte = &werte;
        karte.aussehen = profilAnsicht(auswahl);
        karte.texturen = daten.texturen;
        karte.name = daten.name;
        karte.status = daten.online ? T("konto.online", "Online") : T("konto.offline_stand", "Offline-Stand");
        karte.statusGut = daten.online;
        karte.level = daten.fortschritt ? spielerLevel(werte.fortschritt, daten.fortschritt->spielerXp).level : 0;
        zeichneProfilKarte(d, ka, kb, karte);
        if (profilVorschauAn_) {
            const char* hinweis = T("profil.vorschau_hinweis", "VORSCHAU – noch gesperrt");
            const ImVec2 hm = s.fett->CalcTextSizeA(s.schrift * 0.84f, 10000.0f, 0.0f, hinweis);
            textMitSchatten(d, s.fett, s.schrift * 0.84f, ImVec2(kb.x - hm.x, ka.y - hm.y - 34.0f * m), stilFarbe(s.akzentHell), hinweis);
        }
    }

    // --- Figur drehen: Maus auf der freien rechten Bildhälfte ziehen ---
    if (daten.drehung && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f) &&
        ImGui::GetIO().MouseClickedPos[0].x > vp->Pos.x + 0.60f * bild.x) {
        *daten.drehung += ImGui::GetIO().MouseDelta.x * 0.010f;
    }

    // --- Fußzeile ---
    const float knopfH = std::round(44.0f * m);
    const float knopfY = vp->Pos.y + bild.y - std::round(0.045f * bild.y) - knopfH;
    ImGui::SetCursorScreenPos(ImVec2(links, knopfY));
    if (stilKnopf(T("allgemein.zurueck", "ZURÜCK"), ImVec2(std::round(190.0f * m), knopfH), true)) ergebnis.schliessen = true;
    ImGui::SameLine(0.0f, luecke);
    if (stilKnopf(daten.online ? T("konto.knopf_konto", "KONTO") : T("konto.knopf_anmelden", "ANMELDEN"),
                  ImVec2(std::round(190.0f * m), knopfH))) {
        ergebnis.konto = true;
    }
    if (daten.drehung) {
        const char* tipp = T("profil.drehen_hinweis", "Figur drehen: mit der Maus ziehen");
        const ImVec2 tm = s.normal->CalcTextSizeA(s.schrift * 0.84f, 10000.0f, 0.0f, tipp);
        textMitSchatten(d, s.normal, s.schrift * 0.84f,
                        ImVec2(vp->Pos.x + bild.x - std::round(0.062f * bild.x) - tm.x, karteOben - tm.y - 8.0f * m), stilFarbe(s.blass), tipp);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ergebnis.schliessen = true;

    ImGui::PopStyleVar();
    ImGui::End();
    return ergebnis;
}

} // namespace milly
