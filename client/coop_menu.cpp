// Koop im Menü (M5d, Schritt 14.5 und 14.6): der Koop-Reiter mit Server-Status, Ping und Favoriten
// und die Koop-Lobby mit den Namensschildern unter den 3D-Figuren.
// Gehört zur Klasse Menue (menu.h); liegt in einer eigenen Datei, damit menu.cpp nicht weiter wächst.
#include "client/menu.h"

#include "client/profile_graphics.h"
#include "client/style.h"
#include "client/icons.h"
#include "client/text.h"
#include "client/update_start.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

namespace {

constexpr ImGuiWindowFlags VOLLFLAECHE = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

ImVec2 beginneVollflaeche(const char* name) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin(name, nullptr, VOLLFLAECHE);
    ImGui::PopStyleVar(2);
    return vp->Size;
}

// Was über einen Server in einer Zeile steht: farbiger Punkt und Text.
struct StatusText {
    std::string text;
    ImVec4 farbe, punkt;
};

StatusText beschreibe(const ServerStatus& s) {
    const Stil& st = stil();
    StatusText z;
    z.farbe = st.blass;
    z.punkt = st.linie;
    switch (s.lage) {
    case ServerStatus::Lage::Unbekannt:
    case ServerStatus::Lage::Fragt: z.text = T("coop.querying", "querying …"); break;
    case ServerStatus::Lage::NichtErreichbar:
        z.text = T("coop.unreachable", "unreachable");
        z.farbe = st.schlecht;
        z.punkt = st.schlecht;
        break;
    case ServerStatus::Lage::Erreichbar:
        z.punkt = st.gut;
        z.farbe = st.text;
        z.text = std::to_string(s.pingMs) + " ms";
        if (!s.angaben) {
            if (s.fertig) z.text += T("coop.older_server", "  ·  older server");
            break;
        }
        z.text += Tf("coop.players", "  ·  {0}/{1} players", {std::to_string(s.spieler), std::to_string(s.maxSpieler)});
        if (s.imSpiel) {
            z.text += s.welle > 0 ? Tf("coop.wave", "  ·  Wave {0}", {std::to_string(s.welle)})
                                  : std::string(T("coop.match_in_progress", "  ·  match in progress"));
        } else {
            z.text += T("coop.in_lobby", "  ·  in lobby");
        }
        if (s.allesFrei) z.text += T("coop.all_unlocked", "  ·  all unlocked");
        if (s.version != NETZ_PROTOKOLL_VERSION) {
            z.text += Tf("coop.different_game_version_net_v", "  ·  different game version (net v{0})", {std::to_string(s.version)});
            z.farbe = st.warnung;
            z.punkt = st.warnung;
        } else if (s.spieler >= s.maxSpieler) {
            z.farbe = st.warnung;
            z.punkt = st.warnung;
        }
        break;
    }
    return z;
}

void zeichneStatus(ImDrawList* d, ImVec2 ort, const StatusText& z, float groesse) {
    const Stil& st = stil();
    const float r = std::round(0.24f * groesse);
    d->AddCircleFilled(ImVec2(ort.x + r, ort.y + 0.55f * groesse), r, stilFarbe(z.punkt));
    d->AddText(st.normal, groesse, ImVec2(ort.x + 2.0f * r + 8.0f * st.mass, ort.y), stilFarbe(z.farbe), z.text.c_str());
}

float statusBreite(const StatusText& z, float groesse) {
    const Stil& st = stil();
    return st.normal->CalcTextSizeA(groesse, 10000.0f, 0.0f, z.text.c_str()).x + 2.0f * std::round(0.24f * groesse) + 8.0f * st.mass;
}

// Kleine graue Beschriftung über einem Feld.
void beschriftung(const char* text) {
    const Stil& st = stil();
    ImGui::PushFont(st.normal, st.schrift * 0.82f);
    ImGui::TextColored(st.blass, "%s", text);
    ImGui::PopFont();
}

void zeichneUpdateBannerKoop(ImDrawList* d, const ImVec2& bild, float links, float m, bool gesperrt = false) {
    const HintergrundUpdateStatus upd = hintergrundUpdateStatus();
    if (!upd.verfuegbar && !upd.laedtGerade && !upd.bereitZumNeustart) return;
    const Stil& s = stil();
    const float bannerH = std::round(44.0f * m);
    const float bannerB = std::min(bild.x - 2.0f * links, std::round(980.0f * m));
    const ImVec2 ba(links, std::round(0.018f * bild.y));
    const ImVec2 bb(ba.x + bannerB, ba.y + bannerH);
    const bool hatFehler = !upd.fehler.empty() && !upd.laedtGerade;
    const ImU32 akzentCol = upd.bereitZumNeustart
                                ? IM_COL32(72, 214, 128, 255)
                                : (hatFehler ? IM_COL32(238, 86, 74, 255) : IM_COL32(255, 168, 52, 255));
    const ImU32 bgCol = upd.bereitZumNeustart
                            ? IM_COL32(14, 42, 24, 238)
                            : (hatFehler ? IM_COL32(54, 18, 18, 238) : IM_COL32(48, 22, 10, 236));
    d->AddRectFilled(ba, bb, bgCol, 3.0f * m);
    d->AddRect(ba, bb, akzentCol, 3.0f * m, 0, std::max(1.5f, 1.8f * m));
    d->AddRectFilled(ba, ImVec2(ba.x + std::round(5.0f * m), bb.y), akzentCol);
    const float symH = std::round(20.0f * m);
    menueSymbolBei(d, "warning", ba.x + 12.0f * m, ba.y + 0.5f * (bannerH - symH), symH, akzentCol);

    auto formatMb = [](std::uint64_t bytes) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(bytes) / (1024.0 * 1024.0));
        for (char& c : buf) {
            if (c == '.') c = ',';
        }
        return std::string(buf);
    };
    const std::string standLabel = !upd.versionNeu.empty() ? upd.versionNeu
                                                           : (upd.standNeu > 0 ? std::to_string(upd.standNeu) : std::string());
    std::string bannerText;
    float ladeAnteil = -1.0f;
    if (upd.laedtGerade) {
        if (upd.gesamtBytes > 0) {
            ladeAnteil = std::clamp(static_cast<float>(static_cast<double>(upd.geladenBytes) / static_cast<double>(upd.gesamtBytes)), 0.0f, 1.0f);
            bannerText = Tf("startup.downloading_update_mb", "Downloading update … {0} %  ({1} / {2} MB)",
                            {std::to_string(static_cast<int>(ladeAnteil * 100.0f)), formatMb(upd.geladenBytes),
                             formatMb(upd.gesamtBytes)});
        } else {
            bannerText = T("startup.preparing_update", "Preparing update …");
        }
    } else if (upd.bereitZumNeustart) {
        bannerText = !standLabel.empty()
                         ? Tf("startup.update_ready_restart_to_install", "Update ready ({0}) – restart to install it right away!", {standLabel})
                         : std::string(T("startup.update_ready_restart_to_install_2", "Update ready – restart to install it right away!"));
    } else if (hatFehler) {
        bannerText = Tf("startup.update_error", "Update error: {0}", {Tw(upd.fehler)});
    } else {
        bannerText = !standLabel.empty()
                         ? Tf("startup.new_update_available_version_update", "New update available (version {0}) – update now!", {standLabel})
                         : std::string(T("startup.new_update_available_update_now", "New update available – update now!"));
    }

    const float knopfH = std::round(32.0f * m);
    const float knopfY = ba.y + 0.5f * (bannerH - knopfH);
    const float rechtsPad = 8.0f * m;
    float knopfLinksX = bb.x - rechtsPad;
    ImGui::BeginDisabled(gesperrt);
    if (upd.laedtGerade) {
        const float abbrB = std::round(146.0f * m);
        knopfLinksX = bb.x - abbrB - rechtsPad;
        ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
        if (stilKnopf(T("startup.cancel", "CANCEL"), ImVec2(abbrB, knopfH), false)) {
            brecheInMenueUpdateDownloadAb();
        }
    } else if (upd.bereitZumNeustart) {
        const float einrB = std::round(264.0f * m);
        knopfLinksX = bb.x - einrB - rechtsPad;
        ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
        if (stilKnopf(T("startup.restart_install", "RESTART & INSTALL"), ImVec2(einrB, knopfH), true)) {
            fordereUpdateNeustartAn();
        }
    } else if (hatFehler) {
        const float neuB = std::round(150.0f * m);
        const float retryB = std::round(182.0f * m);
        const float neuX = bb.x - neuB - rechtsPad;
        const float retryX = neuX - retryB - 8.0f * m;
        knopfLinksX = retryX;
        ImGui::SetCursorScreenPos(ImVec2(retryX, knopfY));
        if (stilKnopf(T("startup.try_again", "TRY AGAIN"), ImVec2(retryB, knopfH), true)) {
            starteInMenueUpdateDownload();
        }
        ImGui::SetCursorScreenPos(ImVec2(neuX, knopfY));
        if (stilKnopf(T("startup.restart", "RESTART"), ImVec2(neuB, knopfH), false)) {
            fordereUpdateNeustartAn();
        }
    } else {
        const float updB = std::round(216.0f * m);
        knopfLinksX = bb.x - updB - rechtsPad;
        ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
        if (stilKnopf(T("startup.update_now", "UPDATE NOW"), ImVec2(updB, knopfH), true)) {
            starteInMenueUpdateDownload();
        }
    }
    ImGui::EndDisabled();

    const float tx = ba.x + 12.0f * m + symH + 10.0f * m;
    const float textRechts = knopfLinksX - 14.0f * m;
    const float g = s.schrift * 0.90f;
    const float textY = upd.laedtGerade && ladeAnteil >= 0.0f ? (ba.y + 6.0f * m) : (ba.y + 0.5f * (bannerH - g));
    d->PushClipRect(ImVec2(tx, ba.y), ImVec2(std::max(tx, textRechts), bb.y), true);
    d->AddText(s.fett, g, ImVec2(tx, textY), IM_COL32(255, 236, 198, 255), bannerText.c_str());
    d->PopClipRect();
    if (upd.laedtGerade && ladeAnteil >= 0.0f && textRechts > tx + 40.0f * m) {
        const float balkenB = textRechts - tx;
        const float balkenH = std::round(4.0f * m);
        const ImVec2 pa(tx, bb.y - 9.0f * m);
        d->AddRectFilled(pa, ImVec2(pa.x + balkenB, pa.y + balkenH), stilFarbe(s.flaeche));
        if (balkenB * ladeAnteil > 0.5f) {
            d->AddRectFilled(pa, ImVec2(pa.x + balkenB * ladeAnteil, pa.y + balkenH), IM_COL32(255, 174, 56, 255));
        }
    }
}

} // namespace

// Hält die Abfrage einer Zeile aktuell: fragt neu, wenn sich die Adresse geändert hat (frühestens zum Zeitpunkt
// fruehestens, damit nicht jeder getippte Buchstabe eine Abfrage startet) und sonst alle fünf Sekunden.
void Menue::aktualisiereServerZeile(ServerZeile& z, const std::string& adresse, int port, double jetzt, double fruehestens) {
    const std::uint16_t p = static_cast<std::uint16_t>(std::clamp(port, 1, 65535));
    const bool anders = z.abfrage.adresse() != adresse || z.abfrage.port() != p;
    if (anders) z.gezeigt = ServerStatus{};
    const ServerStatus s = z.abfrage.status();
    const bool laeuft = !anders && s.lage != ServerStatus::Lage::Unbekannt && !s.fertig;
    // Das letzte Ergebnis bleibt stehen, solange neu gefragt wird (sonst flackert die Zeile alle fünf Sekunden).
    if (!anders && s.lage != ServerStatus::Lage::Unbekannt && s.lage != ServerStatus::Lage::Fragt) {
        const bool warNeuAbweichend = s.lage == ServerStatus::Lage::Erreichbar && s.angaben &&
                                      s.version != NETZ_PROTOKOLL_VERSION &&
                                      (!z.gezeigt.angaben || z.gezeigt.version == NETZ_PROTOKOLL_VERSION);
        z.gezeigt = s;
        if (warNeuAbweichend) meldeUpdateErforderlich(true);
    }
    if (adresse.empty()) return;
    if ((anders && jetzt >= fruehestens) || (!anders && !laeuft && jetzt - z.gefragtUm > 5.0)) {
        z.abfrage.starte(adresse, p);
        z.gefragtUm = jetzt;
        if (z.gezeigt.lage == ServerStatus::Lage::Unbekannt) z.gezeigt.lage = ServerStatus::Lage::Fragt;
    }
}

// ---------------------------------------------------------------------------
// Koop-Reiter: Server, Status mit Ping, Favoriten
// ---------------------------------------------------------------------------
KoopVerbindenErgebnis Menue::zeichneKoopVerbinden(Einstellungen& e, bool verbindet, const std::string& status,
                                                  const std::string& fehler, bool zurueckZumHauptmenue,
                                                  const KoopOnlineDaten* online) {
    KoopVerbindenErgebnis ergebnis;
    if (!bereit_) return ergebnis;
    const Stil& s = stil();
    const float m = s.mass;
    const double jetzt = ImGui::GetTime();
    const bool istOnline = online != nullptr && online->angemeldet;

    const ImVec2 bild = beginneVollflaeche("##koop");
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
        koopGeaendertUm_ = -1000.0; // beim Öffnen sofort fragen
        koopRaeumeGefragtUm_ = -1000.0;
    }
    if (istOnline && !verbindet && !online->raeumeLaden && jetzt - koopRaeumeGefragtUm_ > 5.0) {
        koopRaeumeGefragtUm_ = jetzt;
        ergebnis.raeumeAktualisieren = true;
    }
    const float einblenden = stilWeich(ImGui::GetID("einblenden"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);
    const ImU32 dunkel = IM_COL32(4, 6, 9, static_cast<int>(225.0f * einblenden));
    const ImU32 klar = IM_COL32(4, 6, 9, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(0.62f * bild.x, bild.y), dunkel, klar, klar, dunkel);

    // Abfragen aktuell halten (blockiert nie: Jede Abfrage läuft in ihrem eigenen Thread).
    aktualisiereServerZeile(koopServer_, e.koopServer, e.koopPort, jetzt, koopGeaendertUm_ + 0.6);
    for (std::size_t i = 0; i < koopFavorit_.size(); ++i) {
        if (i < e.koopFavoriten.size()) {
            aktualisiereServerZeile(koopFavorit_[i], e.koopFavoriten[i].adresse, e.koopFavoriten[i].port, jetzt, 0.0);
        }
    }

    const float links = std::round(0.062f * bild.x);
    const float breite = std::round(std::min(600.0f * m, istOnline ? bild.x * 0.43f : 600.0f * m));
    zeichneUpdateBannerKoop(d, bild, links, m, verbindet);
    // --- Titel ---------------------------------------------------------------
    const float titelGroesse = std::round(76.0f * m);
    const float titelY = std::round(0.085f * bild.y);
    d->AddText(s.fett, titelGroesse, ImVec2(links - 0.03f * titelGroesse, titelY), stilFarbe(s.text), T("coop.co_op", "CO-OP"));
    const float strichY = titelY + titelGroesse * 1.04f;
    d->AddRectFilled(ImVec2(links, strichY), ImVec2(links + 96.0f * m, strichY + std::round(4.0f * m)), stilFarbe(s.akzent));
    d->AddText(s.normal, std::round(21.0f * m), ImVec2(links, strichY + 14.0f * m), stilFarbe(s.blass),
               T("coop.subtitle", "Up to ten players against the waves."));

    // --- Tafel mit Server und Status (erst der Inhalt, dann die Tafel dahinter) ------
    const float rand = std::round(22.0f * m);
    const ImVec2 tafelA(links, std::round(strichY + 62.0f * m));
    d->ChannelsSplit(2);
    d->ChannelsSetCurrent(1);
    ImGui::SetCursorScreenPos(ImVec2(tafelA.x + rand, tafelA.y + rand));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(breite - 2.0f * rand);
    ImGui::BeginDisabled(verbindet);

    const float portBreite = std::round(120.0f * m);
    const float abstand = ImGui::GetStyle().ItemSpacing.x;
    beschriftung(T("coop.server_address", "SERVER ADDRESS"));
    ImGui::SameLine(breite - 2.0f * rand - portBreite);
    beschriftung(T("coop.port", "PORT"));
    char serverBuf[128] = {};
    std::snprintf(serverBuf, sizeof serverBuf, "%s", e.koopServer.c_str());
    ImGui::SetNextItemWidth(breite - 2.0f * rand - portBreite - abstand);
    if (ImGui::InputText("##server", serverBuf, sizeof serverBuf)) {
        e.koopServer = serverBuf;
        ergebnis.geaendert = true;
        koopGeaendertUm_ = jetzt;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(portBreite);
    if (ImGui::InputInt("##port", &e.koopPort, 0, 0)) {
        e.koopPort = std::clamp(e.koopPort, 1, 65535);
        ergebnis.geaendert = true;
        koopGeaendertUm_ = jetzt;
    }
    ImGui::EndDisabled();

    // Status des Servers im Adressfeld.
    ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
    {
        const ImVec2 ort = ImGui::GetCursorScreenPos();
        zeichneStatus(d, ort, beschreibe(koopServer_.gezeigt), s.schrift);
        ImGui::Dummy(ImVec2(breite - 2.0f * rand, s.schrift * 1.25f));
    }
    if (verbindet && !status.empty()) ImGui::TextColored(s.warnung, "%s", Tw(status).c_str());
    if (!fehler.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + breite - 2.0f * rand);
        ImGui::TextColored(s.schlecht, "%s", Tw(fehler).c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Dummy(ImVec2(0.0f, 4.0f * m));

    const float knopfHoehe = std::round(46.0f * m);
    if (!verbindet) {
        if (stilKnopf(T("coop.connect", "CONNECT"), ImVec2(breite - 2.0f * rand, knopfHoehe), true)) ergebnis.verbinden = true;
        // Als Favorit merken, mit eigenem Namen: nur, wenn dieser Server noch nicht in der Liste steht und Platz ist.
        bool schonFavorit = false;
        for (const KoopFavorit& f : e.koopFavoriten) schonFavorit = schonFavorit || (f.adresse == e.koopServer && f.port == e.koopPort);
        const bool voll = static_cast<int>(e.koopFavoriten.size()) >= KOOP_FAVORITEN_MAX;
        ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
        ImGui::BeginDisabled(schonFavorit || voll || e.koopServer.empty());
        const float merkenBreite = std::round(230.0f * m);
        const float feldHoehe = ImGui::GetFrameHeight();
        ImGui::SetNextItemWidth(breite - 2.0f * rand - merkenBreite - abstand);
        ImGui::InputTextWithHint("##favoritname", T("coop.name_for_the_favorite_e", "Name for the favorite (e.g. My Server)"), koopFavoritName_,
                                 sizeof koopFavoritName_);
        ImGui::SameLine();
        if (stilKnopf(schonFavorit ? T("coop.is_favorite", "IS FAVORITE")
                                   : (voll ? T("coop.favorites_full", "FAVORITES FULL") : T("coop.save_as_favorite", "SAVE AS FAVORITE")),
                      ImVec2(merkenBreite, feldHoehe))) {
            KoopFavorit f;
            f.name = koopFavoritName_[0] != '\0' ? std::string(koopFavoritName_) : e.koopServer;
            f.adresse = e.koopServer;
            f.port = e.koopPort;
            e.koopFavoriten.push_back(f);
            koopFavoritName_[0] = '\0';
            ergebnis.geaendert = true;
        }
        ImGui::EndDisabled();
    } else {
        if (stilKnopf(T("coop.cancel", "CANCEL"), ImVec2(std::round(0.5f * (breite - 2.0f * rand - abstand)), knopfHoehe))) ergebnis.abbrechen = true;
    }
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    const ImVec2 tafelB(tafelA.x + breite, ImGui::GetItemRectMax().y + rand);
    d->ChannelsSetCurrent(0);
    stilTafel(d, tafelA, tafelB, 0.90f);
    d->ChannelsMerge();

    // --- Favoriten -----------------------------------------------------------------
    float y = tafelB.y + std::round(26.0f * m);
    d->AddText(s.normal, s.schrift * 0.86f, ImVec2(links, y), stilFarbe(s.blass),
               e.koopFavoriten.empty() ? T("coop.favorites_none_saved_yet", "FAVORITES  ·  none saved yet") : T("coop.favorites", "FAVORITES"));
    y += std::round(26.0f * m);
    const float zeilenHoehe = std::round(54.0f * m);
    int loeschen = -1;
    ImGui::BeginDisabled(verbindet);
    for (int i = 0; i < static_cast<int>(e.koopFavoriten.size()) && i < KOOP_FAVORITEN_MAX; ++i) {
        KoopFavorit& f = e.koopFavoriten[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        const ImVec2 a(links, y);
        const ImVec2 b(links + breite, y + zeilenHoehe - 4.0f * m);
        const float knopfX = b.x - std::round(40.0f * m);
        ImGui::SetCursorScreenPos(a);
        const bool gewaehlt = f.adresse == e.koopServer && f.port == e.koopPort;
        const bool klick = ImGui::InvisibleButton("zeile", ImVec2(knopfX - a.x - 4.0f * m, b.y - a.y));
        const bool ueber = ImGui::IsItemHovered();
        const float t = stilWeich(ImGui::GetItemID(), ueber ? 1.0f : 0.0f);
        d->AddRectFilled(a, b, stilFarbe(s.grund, 0.78f + 0.12f * t));
        d->AddRectFilled(a, ImVec2(a.x + std::round(3.0f * m), b.y), stilFarbe(gewaehlt ? s.akzent : s.linie, gewaehlt ? 1.0f : 0.4f + 0.6f * t));
        const float tx = a.x + std::round(16.0f * m);
        d->AddText(s.fett, s.schrift, ImVec2(tx, a.y + 5.0f * m), stilFarbe(gewaehlt ? s.akzent : s.text), f.name.c_str());
        const std::string adresse = f.adresse + ":" + std::to_string(f.port);
        if (f.name != f.adresse) {
            d->AddText(s.normal, s.schrift * 0.82f, ImVec2(tx, a.y + 5.0f * m + s.schrift * 1.08f), stilFarbe(s.blass), adresse.c_str());
        }
        const StatusText st = beschreibe(koopFavorit_[static_cast<std::size_t>(i)].gezeigt);
        const float sb = statusBreite(st, s.schrift * 0.9f);
        ImGui::PushClipRect(ImVec2(tx + 180.0f * m, a.y), ImVec2(knopfX - 6.0f * m, b.y), true);
        zeichneStatus(d, ImVec2(std::max(knopfX - 12.0f * m - sb, tx + 180.0f * m), a.y + 0.5f * (b.y - a.y - s.schrift * 0.9f) - 1.0f), st,
                      s.schrift * 0.9f);
        ImGui::PopClipRect();
        if (klick) {
            e.koopServer = f.adresse;
            e.koopPort = f.port;
            ergebnis.geaendert = true;
            koopGeaendertUm_ = -1000.0;
        }
        // Kleines Kreuz: den Favoriten entfernen.
        ImGui::SetCursorScreenPos(ImVec2(knopfX, a.y));
        const bool weg = ImGui::InvisibleButton("weg", ImVec2(b.x - knopfX, b.y - a.y));
        const float tw = stilWeich(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f);
        const ImVec2 mitte(0.5f * (knopfX + b.x), 0.5f * (a.y + b.y));
        const float k = std::round(6.0f * m);
        const ImU32 kreuz = stilFarbe(tw > 0.5f ? s.schlecht : s.blass, 0.55f + 0.45f * tw);
        d->AddLine(ImVec2(mitte.x - k, mitte.y - k), ImVec2(mitte.x + k, mitte.y + k), kreuz, std::max(1.5f, 2.0f * m));
        d->AddLine(ImVec2(mitte.x - k, mitte.y + k), ImVec2(mitte.x + k, mitte.y - k), kreuz, std::max(1.5f, 2.0f * m));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("coop.remove_favorite", "Remove favorite"));
        if (weg) loeschen = i;
        ImGui::PopID();
        y += zeilenHoehe;
    }
    ImGui::EndDisabled();
    if (loeschen >= 0) {
        e.koopFavoriten.erase(e.koopFavoriten.begin() + loeschen);
        // Die Abfragen rücken mit auf (sonst stünde kurz der Status des gelöschten Servers beim nächsten).
        for (auto& zeile : koopFavorit_) zeile.gezeigt = ServerStatus{};
        ergebnis.geaendert = true;
    }

    // --- Online-Räume rechts (nur wenn angemeldet, M6) -----------------------------------
    if (istOnline) {
        const float rLinks = links + breite + std::round(32.0f * m);
        const float rBreite = std::max(std::round(340.0f * m), bild.x - links - rLinks);
        const ImVec2 rA(rLinks, tafelA.y);
        d->ChannelsSplit(2);
        d->ChannelsSetCurrent(1);
        ImGui::SetCursorScreenPos(ImVec2(rA.x + rand, rA.y + rand));
        ImGui::BeginGroup();
        ImGui::BeginDisabled(verbindet);

        stilUeberschrift(T("coop.online_rooms", "ONLINE ROOMS"), 1.12f);
        ImGui::PushFont(s.normal, s.schrift * 0.85f);
        ImGui::TextColored(s.blass, "%s",
                           Tf("coop.signed_in_as_server_save", "Signed in as {0} · server save active", {online->benutzerName}).c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));

        const float innenR = rBreite - 2.0f * rand;
        const float knopfH = std::round(44.0f * m);
        static bool s_koopRaumHardcore = false;
        if (stilKnopf(T("coop.create_new_co_op_room", "CREATE NEW CO-OP ROOM"), ImVec2(innenR, knopfH), true)) {
            ergebnis.raumErstellen = true;
            ergebnis.raumPrivat = koopRaumPrivat_;
            ergebnis.hardcore = s_koopRaumHardcore;
        }
        ImGui::Checkbox(T("coop.private_room_4_character_code", "Private room (4-character code only)"), &koopRaumPrivat_);
        const std::string hcCheck = std::string(T("hardcore.hardcore_mode", "Hardcore Mode")) + " (" + T("hardcore.k_200_xp", "+200 % XP") + ")";
        ImGui::Checkbox(hcCheck.c_str(), &s_koopRaumHardcore);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("hardcore.hardcore_rules_50_health_and", "Hardcore Rules:\n• 50 % Health and Armor\n• No automatic health regeneration\n• Friendly Fire active in Co-op (team fire damages teammates)\n• All weapons and enemies deal significantly more damage\n• Minimal HUD (no crosshair, reduced compass)\n• Reward: +200 % Player and Weapon XP (3× XP)"));
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));

        beschriftung(T("coop.join_with_room_code", "JOIN WITH ROOM CODE"));
        const float codeKnopfB = std::round(170.0f * m);
        ImGui::SetNextItemWidth(std::max(100.0f * m, innenR - codeKnopfB - abstand));
        ImGui::InputTextWithHint("##raumcode", Tw("e.g. K7M2"), koopRaumCode_, 6, ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank);
        ImGui::SameLine();
        const bool hatCode = koopRaumCode_[0] != '\0';
        ImGui::BeginDisabled(!hatCode);
        if (stilKnopf(T("coop.join", "JOIN"), ImVec2(codeKnopfB, ImGui::GetFrameHeight()))) {
            ergebnis.raumBeitreten = true;
            ergebnis.raumCode = koopRaumCode_;
        }
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 14.0f * m));
        beschriftung(T("coop.open_rooms", "OPEN ROOMS"));
        ImGui::SameLine(innenR - std::round(130.0f * m));
        if (stilKnopf(online->raeumeLaden ? T("coop.loading", "LOADING …") : T("coop.reload", "RELOAD"),
                      ImVec2(std::round(130.0f * m), std::round(28.0f * m)))) {
            koopRaeumeGefragtUm_ = jetzt;
            ergebnis.raeumeAktualisieren = true;
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * m));

        if (online->raeume.empty()) {
            ImGui::TextColored(s.blass, "%s", T("coop.no_open_rooms_right_now", "No open rooms right now – just create a new one."));
        } else {
            const float zeileH = std::round(50.0f * m);
            const std::size_t anzahlRaeume = std::min<std::size_t>(online->raeume.size(), static_cast<std::size_t>(MAX_KOOP_RAEUME));
            const bool scrollen = anzahlRaeume > 5;
            if (scrollen) {
                const float verfuegbarH = std::max(std::round(220.0f * m), bild.y - ImGui::GetCursorScreenPos().y - rand - std::round(24.0f * m));
                const float listeH = std::min(static_cast<float>(anzahlRaeume) * zeileH + 4.0f * m, std::min(verfuegbarH, std::round(320.0f * m)));
                ImGui::BeginChild("##raeume_liste", ImVec2(innenR, listeH), false);
            }
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float zeilenB = scrollen ? std::max(innenR - std::round(14.0f * m), std::round(240.0f * m)) : innenR;
            for (std::size_t i = 0; i < anzahlRaeume; ++i) {
                const OffenerRaumInfo& r = online->raeume[i];
                const bool voll = r.spieler >= r.maxSpieler;
                ImGui::PushID(static_cast<int>(i));
                const ImVec2 za = ImGui::GetCursorScreenPos();
                const ImVec2 zb(za.x + zeilenB, za.y + zeileH - 4.0f * m);
                dl->AddRectFilled(za, zb, stilFarbe(s.grund, 0.80f));
                const ImVec4 streifenFarbe = voll ? s.warnung : (r.imSpiel ? s.akzent : s.gut);
                dl->AddRectFilled(za, ImVec2(za.x + std::round(3.0f * m), zb.y), stilFarbe(streifenFarbe));
                const float tx = za.x + std::round(12.0f * m);
                const std::string titel = r.hostName + "  [" + r.code + "]";
                dl->AddText(s.fett, s.schrift * 0.96f, ImVec2(tx, za.y + 4.0f * m), stilFarbe(s.text), titel.c_str());
                if (r.hardcore) {
                    const ImVec2 titelMass = s.fett->CalcTextSizeA(s.schrift * 0.96f, 10000.0f, 0.0f, titel.c_str());
                    const char* hcTag = T("coop.hardcore", "HARDCORE");
                    const float hcG = s.schrift * 0.72f;
                    const ImVec2 hcMass = s.fett->CalcTextSizeA(hcG, 10000.0f, 0.0f, hcTag);
                    const ImVec2 ha(tx + titelMass.x + 8.0f * m, za.y + 5.0f * m);
                    const ImVec2 hb(ha.x + hcMass.x + 10.0f * m, ha.y + hcG + 4.0f * m);
                    dl->AddRectFilled(ha, hb, IM_COL32(198, 42, 34, 238), 3.0f * m);
                    dl->AddText(s.fett, hcG, ImVec2(ha.x + 5.0f * m, ha.y + 2.0f * m), IM_COL32(255, 240, 236, 255), hcTag);
                }
                const std::string spStr = std::to_string(r.spieler);
                const std::string maxStr = std::to_string(r.maxSpieler);
                const std::string info =
                    r.imSpiel
                        ? (r.welle > 0
                               ? Tf("coop.players_running_wave", "{0}/{1} players  ·  Running · Wave {2}", {spStr, maxStr, std::to_string(r.welle)})
                               : Tf("coop.players_running_preparation", "{0}/{1} players  ·  Running · Preparation", {spStr, maxStr}))
                        : Tf("coop.players_in_lobby", "{0}/{1} players  ·  in lobby", {spStr, maxStr});
                dl->AddText(s.normal, s.schrift * 0.82f, ImVec2(tx, za.y + 4.0f * m + s.schrift * 1.05f),
                            stilFarbe(r.imSpiel && !voll ? s.akzentHell : s.blass), info.c_str());
                const float jb = std::round(134.0f * m);
                const float jh = std::round(32.0f * m);
                ImGui::SetCursorScreenPos(ImVec2(zb.x - jb - 8.0f * m, za.y + 0.5f * ((zb.y - za.y) - jh)));
                ImGui::BeginDisabled(voll);
                const char* knopfText =
                    voll ? T("coop.full", "FULL")
                         : (r.imSpiel ? T("coop.join_late", "JOIN LATE") : T("coop.join", "JOIN"));
                if (stilKnopf(knopfText, ImVec2(jb, jh), true)) {
                    ergebnis.raumBeitreten = true;
                    ergebnis.raumCode = r.code;
                }
                ImGui::EndDisabled();
                // Die Zeile als ein Element anmelden: Nur den Cursor weiterzusetzen mag ImGui nicht (sonst roter Rand
                // und „Message from Dear ImGui“). Die nächste Zeile beginnt wie bisher genau zeileH tiefer.
                ImGui::SetCursorScreenPos(za);
                ImGui::Dummy(ImVec2(zeilenB, zeileH - ImGui::GetStyle().ItemSpacing.y));
                ImGui::PopID();
            }
            if (scrollen) ImGui::EndChild();
        }

        ImGui::EndDisabled();
        ImGui::EndGroup();
        const ImVec2 rB(rA.x + rBreite, ImGui::GetItemRectMax().y + rand);
        d->ChannelsSetCurrent(0);
        stilTafel(d, rA, rB, 0.90f);
        d->ChannelsMerge();
    }

    // --- Zurück -------------------------------------------------------------------
    if (!verbindet) {
        ImGui::SetCursorScreenPos(ImVec2(links, std::min(y + 14.0f * m, bild.y - std::round(0.13f * bild.y))));
        if (stilMenueZeile(zurueckZumHauptmenue ? T("common.back", "BACK") : T("coop.single_player", "SINGLE PLAYER"),
                           zurueckZumHauptmenue ? T("common.to_main_menu_esc", "To Main Menu (Esc)")
                                                : T("coop.continue_without_co_op_esc", "Continue without co-op (Esc)"),
                           std::round(520.0f * m))) {
            ergebnis.einzelspieler = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) ergebnis.einzelspieler = true;
        if (!zurueckZumHauptmenue &&
            stilMenueZeile(T("pause.quit_game", "QUIT GAME"), T("common.back_to_windows", "Back to Windows"),
                           std::round(520.0f * m))) {
            ergebnis.beenden = true;
        }
    }

    ImGui::PopStyleVar();
    ImGui::End();
    return ergebnis;
}

// ---------------------------------------------------------------------------
// Koop-Lobby: Namensschilder unter den Figuren, links die Knöpfe
// ---------------------------------------------------------------------------
KoopLobbyErgebnis Menue::zeichneKoopLobby(const KoopLobbyDaten& daten) {
    KoopLobbyErgebnis ergebnis;
    if (!bereit_ || !daten.lobby || !daten.werte) return ergebnis;
    const Stil& s = stil();
    const float m = s.mass;
    const PaketLobbyZustand& lobby = *daten.lobby;

    const ImVec2 bild = beginneVollflaeche("##lobby");
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
    const float einblenden = stilWeich(ImGui::GetID("einblenden"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);
    const ImU32 dunkel = IM_COL32(4, 6, 9, static_cast<int>(215.0f * einblenden));
    const ImU32 klar = IM_COL32(4, 6, 9, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(0.52f * bild.x, bild.y), dunkel, klar, klar, dunkel);
    const ImU32 unten = IM_COL32(4, 6, 9, static_cast<int>(170.0f * einblenden));
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.74f * bild.y), ImVec2(bild.x, bild.y), klar, klar, unten, unten);

    const float links = std::round(0.062f * bild.x);
    zeichneUpdateBannerKoop(d, bild, links, m, false);
    int belegt = 0, bereitZahl = 0, hostPlatz = -1;
    for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
        const LobbySpielerInfo& info = lobby.spieler[static_cast<std::size_t>(i)];
        if (info.belegt && hostPlatz < 0) hostPlatz = i;
        belegt += info.belegt ? 1 : 0;
        bereitZahl += info.belegt && info.bereit ? 1 : 0;
    }

    // --- Titel ---------------------------------------------------------------
    const float titelGroesse = std::round(76.0f * m);
    const float titelY = std::round(0.085f * bild.y);
    d->AddText(s.fett, titelGroesse, ImVec2(links - 0.03f * titelGroesse, titelY), stilFarbe(s.text), T("coop.lobby", "LOBBY"));
    const float strichY = titelY + titelGroesse * 1.04f;
    d->AddRectFilled(ImVec2(links, strichY), ImVec2(links + 96.0f * m, strichY + std::round(4.0f * m)), stilFarbe(s.akzent));
    const std::string codeZusatz = (!lobby.raumCode.empty() && lobby.raumCode != "LOKAL")
                                       ? (std::string(Tw("Room code: ")) + lobby.raumCode + (lobby.raumPrivat ? Tw(" (Private)  ·  ") : Tw("  ·  ")))
                                       : std::string();
    const std::string unter =
        codeZusatz +
        (lobby.allesFrei
             ? Tf("coop.of_players_ready_all_unlocked", "{0} of {1} players  ·  {2} ready  ·  all unlocked, nothing is saved",
                  {std::to_string(belegt), std::to_string(MAX_KOOP_SPIELER), std::to_string(bereitZahl)})
             : Tf("coop.of_players_ready_each_with", "{0} of {1} players  ·  {2} ready  ·  each with their own save data",
                  {std::to_string(belegt), std::to_string(MAX_KOOP_SPIELER), std::to_string(bereitZahl)}));
    d->AddText(s.normal, std::round(21.0f * m), ImVec2(links, strichY + 14.0f * m), stilFarbe(s.blass), unter.c_str());

    // Hardcore-Hinweis sichtbar für alle Spieler in der Lobby
    float knopfStartY = std::round(strichY + 70.0f * m);
    if (lobby.hardcore) {
        const float badgeY = strichY + 46.0f * m;
        const float badgeH = std::round(30.0f * m);
        const char* hcHinweis = T("hardcore.hardcore_mode_active_friendly_fire", "Hardcore Mode active · Friendly Fire ON · +200 % XP");
        const float sh = std::round(18.0f * m);
        const ImVec2 tm = s.fett->CalcTextSizeA(s.schrift * 0.90f, 10000.0f, 0.0f, hcHinweis);
        const ImVec2 ba(links, badgeY);
        const ImVec2 bb(links + sh + tm.x + 28.0f * m, badgeY + badgeH);
        d->AddRectFilled(ba, bb, IM_COL32(145, 28, 22, 220), 3.0f * m);
        d->AddRectFilled(ba, ImVec2(ba.x + std::round(4.0f * m), bb.y), IM_COL32(245, 78, 62, 255));
        menueSymbolBei(d, "hardcore", ba.x + 10.0f * m, ba.y + 0.5f * (badgeH - sh), sh, IM_COL32(255, 215, 205, 255));
        d->AddText(s.fett, s.schrift * 0.90f, ImVec2(ba.x + 16.0f * m + sh, ba.y + 0.5f * (badgeH - s.schrift * 0.90f)),
                   IM_COL32(255, 232, 225, 255), hcHinweis);
        knopfStartY = std::round(badgeY + badgeH + 20.0f * m);
    }

    // --- Knöpfe links -----------------------------------------------------------
    ImGui::SetCursorScreenPos(ImVec2(links, knopfStartY));
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(2.0f * m)));
    const float breite = std::round(520.0f * m);
    if (stilMenueZeile(daten.bereit ? T("coop.not_ready", "NOT READY") : T("coop.ready", "READY"),
                       T("coop.once_everyone_is_ready_the", "Once everyone is ready, the match begins"), breite, !daten.bereit)) {
        ergebnis.bereitWechseln = true;
    }
    if (stilMenueZeile(T("coop.start_now", "START NOW"),
                       T("coop.starts_immediately_even_if_not", "Starts immediately, even if not everyone is ready"), breite)) {
        ergebnis.starten = true;
    }
    if (hostPlatz >= 0 && daten.eigenerPlatz == hostPlatz) {
        const std::string hcLabel = lobby.hardcore ? std::string(T("hardcore.hardcore_on", "HARDCORE: ON"))
                                                   : std::string(T("hardcore.off", "HARDCORE: OFF"));
        if (stilMenueZeile(hcLabel.c_str(),
                           T("hardcore.half_hp_armor_no_regen", "Half HP & Armor · No Regen · Friendly Fire · Minimal HUD · +200 % XP"),
                           breite, lobby.hardcore)) {
            ergebnis.hardcoreWechseln = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("hardcore.hardcore_rules_50_health_and", "Hardcore Rules:\n• 50 % Health and Armor\n• No automatic health regeneration\n• Friendly Fire active in Co-op (team fire damages teammates)\n• All weapons and enemies deal significantly more damage\n• Minimal HUD (no crosshair, reduced compass)\n• Reward: +200 % Player and Weapon XP (3× XP)"));
    }
    if (stilMenueZeile(T("main_menu.workbench", "WORKBENCH"), T("coop.workbench_hint", "Modify weapons and choose loadout (B)"), breite)) {
        ergebnis.werkbank = true;
    }
    if (stilMenueZeile(T("main_menu.progress", "PROGRESSION"),
                       T("pause.progress_hint", "Level, Challenges, Camo and Stats"), breite)) {
        ergebnis.fortschritt = true;
    }
    if (stilMenueZeile(T("main_menu.settings", "SETTINGS"), T("coop.settings_hint", "Controls, display and sound (F1)"), breite)) {
        ergebnis.einstellungen = true;
    }
    ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
    if (stilMenueZeile(T("coop.disconnect", "DISCONNECT"), T("coop.leaves_the_lobby", "Leaves the lobby"), breite)) ergebnis.trennen = true;
    ImGui::PopStyleVar();
    ImGui::EndGroup();

    // --- Übersichtliche 10-Spieler-Trupp-Liste rechts (2x5 3D-Figuren bleiben mittig frei) ---
    {
        const float listeB = std::round(std::clamp(0.24f * bild.x, 320.0f * m, 430.0f * m));
        const float listeX = std::round(bild.x - 0.042f * bild.x - listeB);
        const float listeY = titelY;
        const float kopfH = std::round(44.0f * m);
        const float zeileBelegtH = std::round(56.0f * m);
        const float zeileFreiH = std::round(30.0f * m);
        const float luecke = std::round(5.0f * m);
        float gesamtH = kopfH + 14.0f * m;
        for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
            gesamtH += (lobby.spieler[static_cast<std::size_t>(i)].belegt ? zeileBelegtH : zeileFreiH) + luecke;
        }
        gesamtH += 8.0f * m;
        // Bei sehr vielen belegten Plätzen auf 720p sauber begrenzen und Zeilenhöhe anpassen.
        const float maxH = bild.y - listeY - 24.0f * m;
        const float skalaH = gesamtH > maxH ? (maxH - kopfH - 22.0f * m) / std::max(gesamtH - kopfH - 22.0f * m, 1.0f) : 1.0f;
        const float zBelH = std::max(std::round(zeileBelegtH * skalaH), std::round(40.0f * m));
        const float zFreiH = std::max(std::round(zeileFreiH * skalaH), std::round(22.0f * m));
        const float zLuecke = std::max(std::round(luecke * skalaH), std::round(3.0f * m));
        float echtH = kopfH + 14.0f * m;
        for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
            echtH += (lobby.spieler[static_cast<std::size_t>(i)].belegt ? zBelH : zFreiH) + zLuecke;
        }
        echtH += 6.0f * m;

        const ImVec2 pa(listeX, listeY);
        const ImVec2 pb(listeX + listeB, listeY + echtH);
        stilTafel(d, pa, pb, 0.86f, false);
        d->AddRectFilled(pa, ImVec2(pb.x, pa.y + std::round(3.0f * m)), stilFarbe(s.akzent));

        const std::string kopfLinks = Tf("coop.squad", "SQUAD  ({0}/{1})",
                                         {std::to_string(belegt), std::to_string(MAX_KOOP_SPIELER)});
        const std::string kopfRechts = Tf("coop.ready_2", "{0} ready", {std::to_string(bereitZahl)});
        const float kg = s.schrift * 0.96f;
        d->AddText(s.fett, kg, ImVec2(pa.x + 14.0f * m, pa.y + 13.0f * m), stilFarbe(s.text), kopfLinks.c_str());
        const ImVec2 krm = s.normal->CalcTextSizeA(s.schrift * 0.84f, 10000.0f, 0.0f, kopfRechts.c_str());
        d->AddText(s.normal, s.schrift * 0.84f, ImVec2(pb.x - 14.0f * m - krm.x, pa.y + 15.0f * m),
                   stilFarbe(bereitZahl == belegt && belegt > 0 ? s.gut : s.blass), kopfRechts.c_str());
        d->AddLine(ImVec2(pa.x + 12.0f * m, pa.y + kopfH), ImVec2(pb.x - 12.0f * m, pa.y + kopfH),
                   IM_COL32(255, 255, 255, 26), 1.0f);

        float ry = pa.y + kopfH + 10.0f * m;
        for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
            const LobbySpielerInfo& info = lobby.spieler[static_cast<std::size_t>(i)];
            const float zh = info.belegt ? zBelH : zFreiH;
            const ImVec2 za(pa.x + 12.0f * m, ry);
            const ImVec2 zb(pb.x - 12.0f * m, ry + zh);
            if (!info.belegt) {
                d->AddRectFilled(za, zb, IM_COL32(18, 24, 32, 110), 2.0f * m);
                const std::string freiText = Tf("coop.slot_free", "Slot {0} free", {std::to_string(i + 1)});
                const float fg = s.schrift * 0.78f;
                d->AddText(s.normal, fg, ImVec2(za.x + 12.0f * m, za.y + 0.5f * (zh - fg)), stilFarbe(s.blass, 0.65f),
                           freiText.c_str());
                ry += zh + zLuecke;
                continue;
            }
            const bool ich = i == daten.eigenerPlatz;
            const bool host = i == hostPlatz;
            d->AddRectFilled(za, zb, ich ? IM_COL32(34, 46, 58, 215) : IM_COL32(18, 25, 34, 195), 2.0f * m);
            // Spieler-Profil (v15): das Banner blass hinter der Zeile, links das Profilbild mit Level.
            const Aussehen profil = aussehenAusNetz(*daten.werte, info.aussehen);
            menueProfilBanner(d, *daten.werte, profil.banner, daten.profilTexturen, za.x, za.y, zb.x, zb.y, 0.0f, 0.55f);
            d->AddRectFilledMultiColor(za, zb, IM_COL32(10, 14, 19, 90), IM_COL32(10, 14, 19, 225), IM_COL32(10, 14, 19, 225),
                                       IM_COL32(10, 14, 19, 90));
            d->AddRectFilled(za, ImVec2(za.x + std::round(3.5f * m), zb.y),
                             stilFarbe(info.bereit ? s.gut : (ich ? s.akzent : s.linie)));
            const float bildG = std::round(zh - 8.0f * m);
            const float bildX = za.x + 9.0f * m;
            menueProfilBild(d, *daten.werte, profil.bild, bildX, za.y + 4.0f * m, bildG);
            if (info.aussehen.level > 0 && zh >= 40.0f * m) {
                const std::string lv = std::to_string(info.aussehen.level);
                const float lg = s.schrift * 0.62f;
                const ImVec2 lm = s.fett->CalcTextSizeA(lg, 10000.0f, 0.0f, lv.c_str());
                const ImVec2 la(bildX + bildG - lm.x - 5.0f * m, za.y + 4.0f * m + bildG - lg - 2.0f * m);
                d->AddRectFilled(la, ImVec2(bildX + bildG + 2.0f * m, za.y + 4.0f * m + bildG + 2.0f * m), stilFarbe(s.akzent));
                d->AddText(s.fett, lg, ImVec2(la.x + 3.0f * m, la.y + 1.0f * m), IM_COL32(20, 16, 10, 255), lv.c_str());
            }

            const std::string statusText =
                info.bereit ? std::string(T("coop.ready_3", "READY")) : std::string(T("coop.waiting", "waiting"));
            const float stG = s.schrift * 0.78f;
            const ImVec2 stM = s.fett->CalcTextSizeA(stG, 10000.0f, 0.0f, statusText.c_str());
            const float stX = zb.x - 12.0f * m - stM.x;
            d->AddText(s.fett, stG, ImVec2(stX, za.y + 0.5f * (zh - stG)), stilFarbe(info.bereit ? s.gut : s.blass),
                       statusText.c_str());

            float nx = bildX + bildG + 10.0f * m;
            const float nameG = s.schrift * (skalaH < 0.85f ? 0.88f : 0.96f);
            const float nameY = za.y + (zh >= 48.0f * m ? 7.0f * m : 4.0f * m);
            d->PushClipRect(ImVec2(nx, za.y), ImVec2(stX - 10.0f * m, zb.y), true);
            const std::string nameAnzeige = host ? (info.name + "  [HOST]") : info.name;
            d->AddText(s.fett, nameG, ImVec2(nx, nameY), stilFarbe(ich ? s.akzentHell : s.text), nameAnzeige.c_str());
            const int wk = std::clamp(static_cast<int>(info.primaerWaffe), 0, WAFFEN_ANZAHL - 1);
            const float subG = s.schrift * (skalaH < 0.85f ? 0.72f : 0.78f);
            const std::string sub = Tw(daten.werte->grundwaffe(static_cast<WaffenKlasse>(wk)).name) + "  ·  " +
                                    std::to_string(info.pingMs) + " ms";
            d->AddText(s.normal, subG, ImVec2(nx, zb.y - subG - (zh >= 48.0f * m ? 7.0f * m : 4.0f * m)),
                       stilFarbe(s.blass), sub.c_str());
            d->PopClipRect();
            ry += zh + zLuecke;
        }
    }

    ImGui::PopStyleVar();
    ImGui::End();
    return ergebnis;
}

} // namespace milly
