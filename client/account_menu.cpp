// Anmelde- & Konto-Fenster (M6): Anmelden, Konto frei erstellen, Offline spielen oder Abmelden.
// Im selben M5d-Stil wie der Erster-Start-Schritt und die Werkbank-Reiter.
#include "client/menu.h"

#include "client/style.h"
#include "client/text.h"
#include "core/account.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace milly {

void Menue::leereKontoPasswoerter() {
    std::memset(kontoPasswort_, 0, sizeof kontoPasswort_);
    std::memset(kontoPasswort2_, 0, sizeof kontoPasswort2_);
    kontoLokalFehler_.clear();
}

KontoMenueErgebnis Menue::zeichneKonto(const KontoMenueDaten& daten) {
    KontoMenueErgebnis ergebnis;
    if (!bereit_) return ergebnis;
    const Stil& s = stil();
    const float m = s.mass;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 bild = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(bild);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##konto", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
        kontoLokalFehler_.clear();
        // Server-Adresse aus den Einstellungen vorbelegen (kein Umweg mehr über settings.toml).
        std::snprintf(kontoApi_, sizeof kontoApi_, "%s", daten.apiUrl.c_str());
    }
    const float einblenden = stilWeich(ImGui::GetID("einblenden"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + bild.x, vp->Pos.y + bild.y),
                     IM_COL32(4, 6, 9, static_cast<int>(185.0f * einblenden)));

    const float rand = std::round(34.0f * m);
    const float tafelB = std::round(std::min(580.0f * m, bild.x * 0.92f));
    const float tafelH = std::round(std::min((daten.angemeldet ? 420.0f : (kontoReiter_ == 1 ? 735.0f : 660.0f)) * m, bild.y * 0.92f));
    const ImVec2 ta(std::round(0.5f * (bild.x - tafelB)), std::round(0.5f * (bild.y - tafelH)));
    const ImVec2 tb(ta.x + tafelB, ta.y + tafelH);
    stilTafel(d, ta, tb, 0.97f);
    const float innenB = tafelB - 2.0f * rand;

    const float kleinG = s.schrift * 0.86f;
    d->AddText(s.normal, kleinG, ImVec2(ta.x + rand, ta.y + std::round(24.0f * m)), stilFarbe(s.akzent),
               T("konto.ueber", "ONLINE-KONTO"));
    const float titelG = std::round(56.0f * m);
    const float titelY = ta.y + std::round(24.0f * m) + kleinG * 1.05f;
    d->AddText(s.fett, titelG, ImVec2(ta.x + rand - 0.03f * titelG, titelY), stilFarbe(s.text), "MILLY");
    const float strichY = titelY + titelG * 1.02f;
    d->AddRectFilled(ImVec2(ta.x + rand, strichY), ImVec2(ta.x + rand + 86.0f * m, strichY + std::round(4.0f * m)),
                     stilFarbe(s.akzent));

    float y = strichY + std::round(20.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(ta.x + rand, y));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(innenB);

    if (daten.angemeldet) {
        // Bereits angemeldet: Konto-Status anzeigen + Abmelden / Zurück.
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float r = std::round(5.0f * m);
        d->AddCircleFilled(ImVec2(p.x + r, p.y + s.schrift * 0.65f), r, stilFarbe(s.gut));
        d->AddText(s.fett, s.schrift * 1.25f, ImVec2(p.x + 2.0f * r + 10.0f * m, p.y), stilFarbe(s.text), daten.kontoName.c_str());
        ImGui::Dummy(ImVec2(innenB, s.schrift * 1.5f));

        ImGui::PushTextWrapPos(ta.x + rand + innenB);
        ImGui::TextColored(s.blass, "%s",
                           T("konto.angemeldet_hinweis",
                             "Du bist online angemeldet. Dein Fortschritt (Level, Waffen, Tarnmuster, Aufgaben und Loadouts) "
                             "wird sicher auf dem Server gespeichert – im Solo und im Koop."));
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0.0f, 22.0f * m));

        const float knopfH = std::round(46.0f * m);
        if (stilKnopf(T("konto.abmelden", "ABMELDEN"), ImVec2(innenB, knopfH))) {
            ergebnis.abmelden = true;
            leereKontoPasswoerter();
        }
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        if (stilKnopf(T("allgemein.zurueck", "ZURÜCK"), ImVec2(innenB, knopfH), true)) {
            ergebnis.schliessen = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ergebnis.schliessen = true;
    } else {
        // Zwei volle Reiter: ANMELDEN | KONTO ERSTELLEN
        const float reiterH = std::round(42.0f * m);
        const float halb = std::floor(0.5f * innenB);
        const ImVec2 rStart = ImGui::GetCursorScreenPos();
        auto zeichneReiter = [&](int idx, const char* titel, float x0, float breite) {
            ImGui::SetCursorScreenPos(ImVec2(x0, rStart.y));
            const bool aktiv = kontoReiter_ == idx;
            const bool klick = ImGui::InvisibleButton(idx == 0 ? "##tab_login" : "##tab_reg", ImVec2(breite, reiterH));
            const bool ueber = ImGui::IsItemHovered();
            const float t = stilWeich(ImGui::GetItemID(), (aktiv || ueber) ? 1.0f : 0.0f);
            d->AddRectFilled(ImVec2(x0, rStart.y), ImVec2(x0 + breite, rStart.y + reiterH),
                             stilFarbe(aktiv ? s.flaeche : s.grund, aktiv ? 0.95f : 0.5f + 0.25f * t));
            d->AddRectFilled(ImVec2(x0, rStart.y + reiterH - std::round(3.0f * m)),
                             ImVec2(x0 + breite, rStart.y + reiterH),
                             stilFarbe(aktiv ? s.akzent : s.linie, aktiv ? 1.0f : 0.35f + 0.4f * t));
            const ImVec2 ts = s.fett->CalcTextSizeA(s.schrift, 10000.0f, 0.0f, titel);
            d->AddText(s.fett, s.schrift,
                       ImVec2(std::round(x0 + 0.5f * (breite - ts.x)), std::round(rStart.y + 0.5f * (reiterH - ts.y))),
                       stilFarbe(aktiv ? s.akzent : s.text), titel);
            if (klick && !daten.arbeitet) {
                kontoReiter_ = idx;
                kontoLokalFehler_.clear();
            }
        };
        zeichneReiter(0, T("konto.tab_anmelden", "ANMELDEN"), rStart.x, halb);
        zeichneReiter(1, T("konto.tab_erstellen", "KONTO ERSTELLEN"), rStart.x + halb, innenB - halb);
        ImGui::SetCursorScreenPos(ImVec2(rStart.x, rStart.y + reiterH + std::round(16.0f * m)));

        auto feldTitel = [&](const char* titel) {
            ImGui::PushFont(s.normal, s.schrift * 0.84f);
            ImGui::TextColored(s.blass, "%s", titel);
            ImGui::PopFont();
        };

        ImGui::BeginDisabled(daten.arbeitet);
        feldTitel(T("konto.benutzername", "BENUTZERNAME"));
        ImGui::InputText("##k_name", kontoName_, sizeof kontoName_);
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));

        feldTitel(T("konto.passwort", "PASSWORT"));
        const bool enter1 = ImGui::InputText("##k_pw", kontoPasswort_, sizeof kontoPasswort_,
                                             ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        bool enter2 = false;
        if (kontoReiter_ == 1) {
            ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
            feldTitel(T("konto.passwort_wiederholen", "PASSWORT WIEDERHOLEN"));
            enter2 = ImGui::InputText("##k_pw2", kontoPasswort2_, sizeof kontoPasswort2_,
                                      ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        }
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        feldTitel(T("konto.server", "SERVER-ADRESSE (API)"));
        const bool enter3 = ImGui::InputTextWithHint("##k_api", "https://milly-api.example.com", kontoApi_,
                                                     sizeof kontoApi_, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        if (daten.arbeitet && !daten.statusText.empty()) {
            ImGui::TextColored(s.warnung, "%s", Tw(daten.statusText).c_str());
        } else {
            const std::string& zeigeFehler = !kontoLokalFehler_.empty() ? kontoLokalFehler_ : daten.fehler;
            if (!zeigeFehler.empty()) {
                ImGui::PushTextWrapPos(ta.x + rand + innenB);
                ImGui::TextColored(s.schlecht, "%s", Tw(zeigeFehler).c_str());
                ImGui::PopTextWrapPos();
            } else {
                ImGui::PushTextWrapPos(ta.x + rand + innenB);
                ImGui::PushFont(s.normal, s.schrift * 0.86f);
                ImGui::TextColored(s.blass, "%s",
                                   kontoReiter_ == 1
                                       ? T("konto.hinweis_erstellen", "3–20 Zeichen (Buchstaben, Ziffern, _ oder -), Passwort ab 8 Zeichen.")
                                       : T("konto.hinweis_anmelden", "Nach der Anmeldung bleibst du automatisch eingeloggt. Übertragung per HTTPS."));
                ImGui::PopFont();
                ImGui::PopTextWrapPos();
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
        const float knopfH = std::round(46.0f * m);
        ImGui::BeginDisabled(daten.arbeitet);
        const bool los = stilKnopf(kontoReiter_ == 1 ? T("konto.knopf_erstellen", "KONTO ERSTELLEN")
                                                     : T("konto.knopf_anmelden", "ANMELDEN"),
                                   ImVec2(innenB, knopfH), true) ||
                         enter1 || enter2 || enter3;
        if (los) {
            const std::string nameStr = kontoName_;
            const std::string pwStr = kontoPasswort_;
            // Server-Adresse bereinigen: Leerraum weg, ohne Schema gilt HTTPS.
            std::string apiStr = kontoApi_;
            const auto leer = [](unsigned char c) { return std::isspace(c) != 0; };
            while (!apiStr.empty() && leer(static_cast<unsigned char>(apiStr.back()))) apiStr.pop_back();
            while (!apiStr.empty() && leer(static_cast<unsigned char>(apiStr.front()))) apiStr.erase(apiStr.begin());
            if (!apiStr.empty() && apiStr.find("://") == std::string::npos) apiStr = "https://" + apiStr;
            std::snprintf(kontoApi_, sizeof kontoApi_, "%s", apiStr.c_str());
            ergebnis.apiUrl = apiStr;
            std::string f;
            if (apiStr.empty()) {
                kontoLokalFehler_ = T("konto.fehler_server_leer", "Bitte die Server-Adresse (API) eingeben.");
            } else if (kontoReiter_ == 1) {
                if (!benutzernameGueltig(nameStr, &f)) {
                    kontoLokalFehler_ = f;
                } else if (!passwortGueltig(pwStr, &f)) {
                    kontoLokalFehler_ = f;
                } else if (pwStr != std::string(kontoPasswort2_)) {
                    kontoLokalFehler_ = T("konto.fehler_pw_ungleich", "Die beiden Passwörter stimmen nicht überein.");
                } else {
                    kontoLokalFehler_.clear();
                    ergebnis.registrieren = true;
                    ergebnis.name = nameStr;
                    ergebnis.passwort = pwStr;
                }
            } else {
                if (nameStr.empty() || pwStr.empty()) {
                    kontoLokalFehler_ = T("konto.fehler_leer", "Bitte Benutzername und Passwort eingeben.");
                } else {
                    kontoLokalFehler_.clear();
                    ergebnis.anmelden = true;
                    ergebnis.name = nameStr;
                    ergebnis.passwort = pwStr;
                }
            }
        }
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
        const ImVec2 trennP = ImGui::GetCursorScreenPos();
        d->AddLine(trennP, ImVec2(trennP.x + innenB, trennP.y), stilFarbe(s.linie, 0.55f));
        ImGui::Dummy(ImVec2(0.0f, 12.0f * m));

        if (daten.beimStart) {
            if (stilKnopf(T("konto.offline_spielen", "OFFLINE SPIELEN"), ImVec2(innenB, std::round(42.0f * m)))) {
                ergebnis.offlineSpielen = true;
            }
            ImGui::PushTextWrapPos(ta.x + rand + innenB);
            ImGui::PushFont(s.normal, s.schrift * 0.82f);
            ImGui::TextColored(s.blass, "%s",
                               T("konto.offline_hinweis",
                                 "Getrennter lokaler Offline-Spielstand (wird nicht aufs Online-Konto übertragen)."));
            ImGui::PopFont();
            ImGui::PopTextWrapPos();
            if (!daten.arbeitet && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) {
                ergebnis.offlineSpielen = true;
            }
        } else {
            if (stilKnopf(T("allgemein.zurueck", "ZURÜCK"), ImVec2(innenB, std::round(42.0f * m)))) {
                ergebnis.schliessen = true;
            }
            if (!daten.arbeitet && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) {
                ergebnis.schliessen = true;
            }
        }
    }

    ImGui::PopItemWidth();
    ImGui::EndGroup();

    ImGui::PopStyleVar();
    ImGui::End();
    return ergebnis;
}

} // namespace milly
