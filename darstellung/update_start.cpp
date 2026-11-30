#include "darstellung/update_start.h"

// Der Spielkern zuerst: raylib legt danach eigene Namen fest (z. B. PI), die sich sonst mit kern/mathe.h beissen.
#include "kern/update.h"

#include "darstellung/ladebild.h"
#include "darstellung/text.h"
#include "darstellung/update_schluessel.h"

#include <raylib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <thread>

namespace milly {

namespace {

OeffentlicherSchluessel spielSchluessel() {
    OeffentlicherSchluessel s{};
    std::copy(std::begin(UPDATE_OEFFENTLICHER_SCHLUESSEL), std::end(UPDATE_OEFFENTLICHER_SCHLUESSEL), s.begin());
    return s;
}

bool schluesselIstLeer(const OeffentlicherSchluessel& s) {
    return std::all_of(s.begin(), s.end(), [](std::uint8_t b) { return b == 0; });
}

std::string megabyte(std::uint64_t bytes) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", static_cast<double>(bytes) / (1024.0 * 1024.0));
    for (char& c : text) {
        if (c == '.') c = ',';
    }
    return text;
}

} // namespace

std::string paketVersionText() {
    const PaketInfo info = lesePaketInfo(".");
    if (!info.istPaket) return "";
    return Tw("Stand ") + (info.version.empty() ? std::to_string(info.stand) : info.version);
}

void raeumeNachUpdateAuf() {
    raeumeUpdateAuf(".");
}

UpdateStartErgebnis pruefeUpdateBeimStart(int schriftKandidat, int akzent, bool sichtbar, double fehlerSekunden) {
    UpdateStartErgebnis ergebnis;
    auto notiere = [&](const std::string& zeile) { ergebnis.protokoll.push_back(zeile); };
    const PaketInfo paket = lesePaketInfo(".");
    if (!paket.istPaket) {
        notiere("Update: aus (dieser Ordner ist kein Paket für Freunde)");
        return ergebnis;
    }
    const OeffentlicherSchluessel schluessel = spielSchluessel();
    if (schluesselIstLeer(schluessel)) {
        notiere("Update: aus (in diesem Programm steckt kein Schlüssel zum Prüfen)");
        return ergebnis;
    }
    raeumeUpdateAuf("."); // Reste vom letzten Update
    Ladebild bild(schriftKandidat, akzent);
    auto zeige = [&](const char* text, float anteil = -1.0f, const char* klein = nullptr) {
        if (sichtbar) bild.zeichne(text, anteil, klein);
    };
    // Eine Fehlermeldung bleibt kurz stehen (Taste oder Klick überspringt), dann startet das Spiel wie es ist.
    auto zeigeFehler = [&](const std::string& grund) {
        notiere("Update FEHLGESCHLAGEN: " + grund);
        if (!sichtbar) return;
        const double bis = GetTime() + fehlerSekunden;
        while (GetTime() < bis && !WindowShouldClose()) {
            bild.zeichne(T("start.update_fehler", "Update fehlgeschlagen – das Spiel startet mit der bisherigen Version."), -1.0f, Tw(grund).c_str());
            if (GetKeyPressed() != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) break;
            WaitTime(0.02);
        }
    };
    auto spieleEin = [&]() {
        zeige(T("start.update_einrichten", "Update wird eingerichtet …"));
        std::string fehler;
        std::vector<std::string> geaendert;
        if (!wendeUpdateAn(".", schluessel, &fehler, &geaendert)) {
            zeigeFehler(fehler);
            return false;
        }
        const PaketInfo danach = lesePaketInfo(".");
        notiere("Update eingespielt: Stand " + std::to_string(paket.stand) + " -> " + std::to_string(danach.stand) + " (" +
                danach.version + "), " + std::to_string(geaendert.size()) + " Dateien ersetzt");
        ergebnis.neustart = true;
        return true;
    };

    // Liegt noch ein fertig geladenes Update vom letzten Mal im Wartebereich (z. B. PC mitten im Einrichten
    // ausgeschaltet), wird es zuerst eingespielt.
    if (updateWartet(".")) {
        notiere("Update: Im Wartebereich liegt ein fertig geladenes Update vom letzten Start");
        if (spieleEin()) return ergebnis;
    }

    UpdateAuftrag auftrag;
    auftrag.server = paket.server;
    auftrag.port = paket.port;
    auftrag.wurzel = ".";
    auftrag.schluessel = schluessel;
    UpdateFortschritt fortschritt;
    UpdateBericht bericht;
    const auto start = std::chrono::steady_clock::now();
    std::thread faden([&]() { bericht = ladeUpdate(auftrag, fortschritt); });
    while (fortschritt.phase.load() != UpdateFortschritt::Fertig) {
        if (!sichtbar) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        const int phase = fortschritt.phase.load();
        if (phase == UpdateFortschritt::Laden) {
            const std::uint64_t gesamt = fortschritt.gesamt.load(), geladen = fortschritt.geladen.load();
            const float anteil = gesamt > 0 ? static_cast<float>(static_cast<double>(geladen) / static_cast<double>(gesamt)) : 1.0f;
            const std::string text = Tf("start.update_laden", "Update wird geladen … {0} %", {std::to_string(static_cast<int>(anteil * 100.0f))});
            const std::string klein =
                Tf("start.update_laden_klein", "{0} von {1} MB  ·  Esc überspringt das Update", {megabyte(geladen), megabyte(gesamt)});
            bild.zeichne(text.c_str(), anteil, klein.c_str());
        } else if (phase == UpdateFortschritt::Pruefen) {
            bild.zeichne(T("start.update_pruefen", "Update gefunden – Dateien werden geprüft …"));
        } else {
            bild.zeichne(T("start.update_suche", "Suche nach Updates …"));
        }
        if (IsKeyPressed(KEY_ESCAPE) || WindowShouldClose()) fortschritt.abbruch.store(true);
        WaitTime(0.016);
    }
    faden.join();
    const double dauer = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    char zeile[512];
    using Ergebnis = UpdateBericht::Ergebnis;
    switch (bericht.ergebnis) {
    case Ergebnis::Aktuell:
        std::snprintf(zeile, sizeof zeile, "Update: aktuell (Stand %llu, Server %s:%d hat %llu; %.2f s)",
                      static_cast<unsigned long long>(bericht.standAlt), paket.server.c_str(), static_cast<int>(paket.port),
                      static_cast<unsigned long long>(bericht.standNeu), dauer);
        notiere(zeile);
        break;
    case Ergebnis::KeinDienst:
        std::snprintf(zeile, sizeof zeile, "Update: nicht geprüft (%s; Server %s:%d; %.2f s)", bericht.meldung.c_str(),
                      paket.server.c_str(), static_cast<int>(paket.port), dauer);
        notiere(zeile);
        break;
    case Ergebnis::Abgebrochen:
        notiere("Update: übersprungen (Esc). Das Spiel startet mit der bisherigen Version.");
        break;
    case Ergebnis::Fehler:
        zeigeFehler(bericht.meldung);
        break;
    case Ergebnis::Bereit:
        std::snprintf(zeile, sizeof zeile, "Update geladen: Stand %llu -> %llu (%s), %d Dateien (%s MB) in %.2f s, %d unverändert",
                      static_cast<unsigned long long>(bericht.standAlt), static_cast<unsigned long long>(bericht.standNeu),
                      bericht.versionNeu.c_str(), bericht.dateienGeladen, megabyte(bericht.bytesGeladen).c_str(), dauer,
                      bericht.dateienGleich);
        notiere(zeile);
        spieleEin();
        break;
    }
    return ergebnis;
}

// --- Hintergrund-Update-Prüfung & In-Menü-Download im laufenden Spiel --------------------------------
namespace {

struct HintergrundUpdateZustand {
    std::mutex sperre;
    HintergrundUpdateStatus status;
    bool neustartWunsch = false;
    bool paketGeprueft = false;
    bool istPaket = false;
    PaketInfo paket;
    bool gestartet = false;
    bool pruefWunsch = false;
    std::chrono::steady_clock::time_point letztePruefung{};
    std::atomic<bool> laeuft{false};
    std::atomic<bool> stopp{false};
    std::thread faden;

    std::atomic<bool> downloadLaeuft{false};
    UpdateFortschritt downloadFortschritt;
    std::thread downloadFaden;
};

HintergrundUpdateZustand& hgZustand() {
    static HintergrundUpdateZustand z;
    return z;
}

void initPaketGesperrt(HintergrundUpdateZustand& z) {
    if (z.paketGeprueft) return;
    z.paketGeprueft = true;
    z.paket = lesePaketInfo(".");
    z.istPaket = z.paket.istPaket && !z.paket.server.empty();
    z.status.istPaket = z.istPaket;
    z.status.standLokal = z.paket.stand;
    z.letztePruefung = std::chrono::steady_clock::now();
    z.gestartet = true;
    if (z.istPaket && updateWartet(".")) {
        z.status.verfuegbar = true;
        z.status.bereitZumNeustart = true;
    }
}

} // namespace

void aktualisiereHintergrundUpdate(bool pruefenErlaubt) {
    HintergrundUpdateZustand& z = hgZustand();
    if (z.stopp.load()) return;

    // Fertige Worker-Threads einsammeln, ohne den Hauptthread zu blockieren.
    if (!z.laeuft.load() && z.faden.joinable()) {
        z.faden.join();
    }
    if (!z.downloadLaeuft.load() && z.downloadFaden.joinable()) {
        z.downloadFaden.join();
    }
    if (!pruefenErlaubt || z.laeuft.load() || z.downloadLaeuft.load()) return;

    PaketInfo lokal;
    {
        std::lock_guard<std::mutex> lock(z.sperre);
        initPaketGesperrt(z);
        if (!z.istPaket) return;
        const bool erzwungen = z.pruefWunsch;
        // Wenn bereits ein Update-Stand bekannt ist (und kein manueller/Protokoll-Wunsch offen ist), nicht weiter pollen.
        if (!erzwungen && z.status.verfuegbar && z.status.standNeu > 0 && !z.status.protokollFehler) return;
        const auto jetzt = std::chrono::steady_clock::now();
        // Regel-Intervall im Menü: 30 s; nach fehlgeschlagenem Versuch schneller nach 10 s erneut fragen.
        const auto intervall = (z.status.hatGeprueft && !z.status.letztePruefungOk) ? std::chrono::seconds(10)
                                                                                     : std::chrono::seconds(30);
        if (!erzwungen && z.gestartet && (jetzt - z.letztePruefung) < intervall) return;
        z.pruefWunsch = false;
        z.letztePruefung = jetzt;
        z.status.prueftGerade = true;
        lokal = z.paket;
    }

    z.laeuft.store(true);
    z.faden = std::thread([lokal]() {
        HintergrundUpdateZustand& zs = hgZustand();
        using Uhr = std::chrono::steady_clock;
        using Ms = std::chrono::milliseconds;
        bool erreichbar = false;
        bool hatInfo = false;
        PaketUpdateInfo info;

        NetzClient netz;
        if (netz.verbinde(lokal.server, lokal.port, nullptr)) {
            std::vector<NetzClient::Nachricht> post;
            bool verbunden = false, getrennt = false;
            auto bis = Uhr::now() + Ms(3500);
            while (!verbunden && !getrennt && !zs.stopp.load() && Uhr::now() < bis) {
                netz.aktualisiereMitWartezeit(post, 20);
                for (const NetzClient::Nachricht& n : post) {
                    if (n.art == NetzClient::Nachricht::Art::Verbunden) verbunden = true;
                    if (n.art == NetzClient::Nachricht::Art::Getrennt) getrennt = true;
                }
            }
            if (verbunden && !zs.stopp.load()) {
                erreichbar = true;
                netz.sende(packeUpdateInfoAnfrage(), true);
                bis = Uhr::now() + Ms(3000);
                while (!hatInfo && !getrennt && !zs.stopp.load() && Uhr::now() < bis) {
                    netz.aktualisiereMitWartezeit(post, 20);
                    for (const NetzClient::Nachricht& n : post) {
                        if (n.art == NetzClient::Nachricht::Art::Getrennt) getrennt = true;
                        if (n.art == NetzClient::Nachricht::Art::Paket && n.paketArt == PaketArt::UpdateInfo) {
                            hatInfo = entpackeUpdateInfo(n.daten.data(), n.daten.size(), info);
                        }
                    }
                }
            }
            netz.trenne();
        }

        if (!zs.stopp.load()) {
            std::lock_guard<std::mutex> lock(zs.sperre);
            zs.status.prueftGerade = false;
            zs.status.hatGeprueft = true;
            zs.status.letztePruefungOk = erreichbar && hatInfo;
            if (hatInfo && info.vorhanden && info.stand > lokal.stand) {
                zs.status.verfuegbar = true;
                zs.status.standNeu = info.stand;
                zs.status.versionNeu = info.version;
            } else if (hatInfo && info.vorhanden && info.stand <= lokal.stand && !zs.status.protokollFehler) {
                if (updateWartet(".")) {
                    zs.status.verfuegbar = true;
                    zs.status.bereitZumNeustart = true;
                } else {
                    zs.status.verfuegbar = false;
                    zs.status.bereitZumNeustart = false;
                }
            }
        }
        zs.laeuft.store(false);
    });
}

void fordereUpdatePruefungAn(bool sofort) {
    HintergrundUpdateZustand& z = hgZustand();
    if (z.stopp.load()) return;
    std::lock_guard<std::mutex> lock(z.sperre);
    initPaketGesperrt(z);
    if (!z.istPaket) return;
    if (z.laeuft.load() || z.downloadLaeuft.load()) return;
    const auto jetzt = std::chrono::steady_clock::now();
    if (!sofort && z.gestartet && (jetzt - z.letztePruefung) < std::chrono::seconds(5)) return;
    z.pruefWunsch = true;
    if (sofort) z.status.fehler.clear();
}

void meldeUpdateErforderlich(bool protokollFehler) {
    HintergrundUpdateZustand& z = hgZustand();
    std::lock_guard<std::mutex> lock(z.sperre);
    initPaketGesperrt(z);
    z.status.verfuegbar = true;
    if (protokollFehler) z.status.protokollFehler = true;
    if (z.istPaket && z.status.standNeu == 0 && !z.laeuft.load() && !z.downloadLaeuft.load()) {
        z.pruefWunsch = true;
    }
}

void meldeUpdateStandVomServer(unsigned serverProtokoll, std::uint64_t serverStand, const std::string& serverVersion) {
    HintergrundUpdateZustand& z = hgZustand();
    if (z.stopp.load()) return;
    std::lock_guard<std::mutex> lock(z.sperre);
    initPaketGesperrt(z);
    const bool protoAnders = (serverProtokoll != 0u && serverProtokoll != NETZ_PROTOKOLL_VERSION);
    const bool standNeuer = (z.istPaket && serverStand > z.paket.stand);
    if (protoAnders || standNeuer) {
        z.status.verfuegbar = true;
        if (protoAnders) z.status.protokollFehler = true;
        if (serverStand > z.status.standNeu) {
            z.status.standNeu = serverStand;
            if (!serverVersion.empty()) z.status.versionNeu = serverVersion;
        } else if (z.status.versionNeu.empty() && !serverVersion.empty()) {
            z.status.versionNeu = serverVersion;
        }
        if (z.istPaket && z.status.standNeu == 0 && !z.laeuft.load() && !z.downloadLaeuft.load()) {
            z.pruefWunsch = true;
        }
    }
}

void starteInMenueUpdateDownload() {
    HintergrundUpdateZustand& z = hgZustand();
    if (z.stopp.load() || z.downloadLaeuft.load()) return;
    if (z.downloadFaden.joinable()) z.downloadFaden.join();

    PaketInfo lokal;
    const OeffentlicherSchluessel schluessel = spielSchluessel();
    {
        std::lock_guard<std::mutex> lock(z.sperre);
        initPaketGesperrt(z);
        if (z.status.bereitZumNeustart && updateWartet(".")) {
            z.neustartWunsch = true;
            return;
        }
        if (!z.istPaket || schluesselIstLeer(schluessel)) {
            z.neustartWunsch = true;
            return;
        }
        lokal = z.paket;
        z.status.laedtGerade = true;
        z.status.geladenBytes = 0;
        z.status.gesamtBytes = 0;
        z.status.fehler.clear();
    }

    z.downloadFortschritt.phase.store(UpdateFortschritt::Verbinden);
    z.downloadFortschritt.geladen.store(0);
    z.downloadFortschritt.gesamt.store(0);
    z.downloadFortschritt.abbruch.store(false);
    z.downloadLaeuft.store(true);

    z.downloadFaden = std::thread([lokal, schluessel]() {
        HintergrundUpdateZustand& zs = hgZustand();
        UpdateAuftrag auftrag;
        auftrag.server = lokal.server;
        auftrag.port = lokal.port;
        auftrag.wurzel = ".";
        auftrag.schluessel = schluessel;
        auftrag.verbindenMs = 4000;
        auftrag.stilleMs = 15000;

        const UpdateBericht bericht = ladeUpdate(auftrag, zs.downloadFortschritt);
        if (!zs.stopp.load()) {
            std::lock_guard<std::mutex> lock(zs.sperre);
            zs.status.laedtGerade = false;
            zs.status.geladenBytes = zs.downloadFortschritt.geladen.load();
            zs.status.gesamtBytes = zs.downloadFortschritt.gesamt.load();
            using Ergebnis = UpdateBericht::Ergebnis;
            switch (bericht.ergebnis) {
            case Ergebnis::Bereit:
                zs.status.verfuegbar = true;
                zs.status.bereitZumNeustart = true;
                if (bericht.standNeu > 0) zs.status.standNeu = bericht.standNeu;
                if (!bericht.versionNeu.empty()) zs.status.versionNeu = bericht.versionNeu;
                zs.status.fehler.clear();
                zs.neustartWunsch = true;
                break;
            case Ergebnis::Aktuell:
                zs.status.hatGeprueft = true;
                zs.status.letztePruefungOk = true;
                if (!zs.status.protokollFehler) zs.status.verfuegbar = false;
                zs.status.bereitZumNeustart = false;
                zs.status.fehler.clear();
                break;
            case Ergebnis::Abgebrochen:
                zs.status.fehler.clear();
                break;
            case Ergebnis::KeinDienst:
            case Ergebnis::Fehler:
                zs.status.fehler = bericht.meldung;
                break;
            }
        }
        zs.downloadLaeuft.store(false);
    });
}

void brecheInMenueUpdateDownloadAb() {
    HintergrundUpdateZustand& z = hgZustand();
    z.downloadFortschritt.abbruch.store(true);
}

HintergrundUpdateStatus hintergrundUpdateStatus() {
    HintergrundUpdateZustand& z = hgZustand();
    std::lock_guard<std::mutex> lock(z.sperre);
    initPaketGesperrt(z);
    HintergrundUpdateStatus kopie = z.status;
    if (z.downloadLaeuft.load()) {
        kopie.laedtGerade = true;
        kopie.geladenBytes = z.downloadFortschritt.geladen.load();
        kopie.gesamtBytes = z.downloadFortschritt.gesamt.load();
    }
    return kopie;
}

void fordereUpdateNeustartAn() {
    HintergrundUpdateZustand& z = hgZustand();
    std::lock_guard<std::mutex> lock(z.sperre);
    z.neustartWunsch = true;
}

bool nehmeUpdateNeustartWunsch() {
    HintergrundUpdateZustand& z = hgZustand();
    std::lock_guard<std::mutex> lock(z.sperre);
    const bool w = z.neustartWunsch;
    z.neustartWunsch = false;
    return w;
}

void beendeHintergrundUpdate() {
    HintergrundUpdateZustand& z = hgZustand();
    z.stopp.store(true);
    z.downloadFortschritt.abbruch.store(true);
    if (z.faden.joinable()) z.faden.join();
    if (z.downloadFaden.joinable()) z.downloadFaden.join();
}

// --- Werkzeuge zum Veröffentlichen -------------------------------------------------------------------
int werkzeugSchluesselErzeugen(const std::string& geheimDatei, const std::string& kopfDatei) {
    std::error_code ec;
    if (std::filesystem::exists(geheimDatei, ec)) {
        std::printf("FEHLER: %s gibt es schon. Ein vorhandener Schluessel wird nie ueberschrieben\n"
                    "        (sonst koennten die Spiele deiner Freunde keine Updates mehr annehmen).\n",
                    geheimDatei.c_str());
        return 2;
    }
    GeheimerSchluessel geheim{};
    if (!erzeugeSchluesselpaar(geheim)) {
        std::printf("FEHLER: Windows konnte kein Schluesselpaar erzeugen.\n");
        return 1;
    }
    // Probe: unterschreiben und pruefen, bevor irgendetwas gespeichert wird.
    const char probe[] = "milly";
    Signatur sig{};
    if (!signiere(reinterpret_cast<const std::uint8_t*>(probe), sizeof probe, geheim, sig) ||
        !pruefeSignatur(reinterpret_cast<const std::uint8_t*>(probe), sizeof probe, sig.data(), sig.size(), oeffentlicherTeil(geheim))) {
        std::printf("FEHLER: Die Probe-Unterschrift liess sich nicht pruefen.\n");
        return 1;
    }
    if (!schreibeDatei(geheimDatei, geheim.data(), geheim.size())) {
        std::printf("FEHLER: %s konnte nicht geschrieben werden.\n", geheimDatei.c_str());
        return 1;
    }
    const OeffentlicherSchluessel o = oeffentlicherTeil(geheim);
    std::string kopf =
        "// Oeffentlicher Schluessel des Selbst-Updaters (M5d, Schritt 17). Erzeugt von\n"
        "// `milly.exe --update-schluessel-erzeugen` (siehe werkzeuge\\veroeffentlichen.ps1); nicht von Hand aendern.\n"
        "// Mit ihm prueft das Spiel, ob ein Update von Ammar stammt. Er ist nicht geheim. Der geheime Teil liegt nur\n"
        "// auf Ammars PC, ausserhalb des Projektordners.\n"
        "#pragma once\n\nnamespace milly {\n\ninline constexpr unsigned char UPDATE_OEFFENTLICHER_SCHLUESSEL[64] = {";
    for (std::size_t i = 0; i < o.size(); ++i) {
        char zahl[16];
        std::snprintf(zahl, sizeof zahl, "%s0x%02x,", i % 12 == 0 ? "\n    " : " ", static_cast<unsigned>(o[i]));
        kopf += zahl;
    }
    kopf += "\n};\n\n} // namespace milly\n";
    if (!schreibeDatei(kopfDatei, kopf.data(), kopf.size())) {
        std::printf("FEHLER: %s konnte nicht geschrieben werden.\n", kopfDatei.c_str());
        return 1;
    }
    std::printf("Geheimer Schluessel: %s (96 Bytes; nur auf diesem PC, bitte sichern)\n", geheimDatei.c_str());
    std::printf("Oeffentlicher Schluessel: %s\n", alsHex(o.data(), o.size()).c_str());
    std::printf("Kopfdatei fuer das Spiel: %s (danach neu bauen)\n", kopfDatei.c_str());
    return 0;
}

int werkzeugPaketUnterschreiben(const std::string& ordner, const std::string& geheimDatei, unsigned long long stand,
                                const std::string& version) {
    std::vector<std::uint8_t> roh;
    if (!leseDatei(geheimDatei, roh, 4096) || roh.size() != GEHEIM_BYTES) {
        std::printf("FEHLER: Der geheime Schluessel fehlt oder ist unvollstaendig: %s\n", geheimDatei.c_str());
        return 2;
    }
    GeheimerSchluessel geheim{};
    std::copy(roh.begin(), roh.end(), geheim.begin());
    if (oeffentlicherTeil(geheim) != spielSchluessel()) {
        std::printf("FEHLER: Dieser Schluessel passt nicht zu dem, der im Spiel steckt (darstellung\\update_schluessel.h).\n"
                    "        Die Spiele deiner Freunde wuerden dieses Update ablehnen. Es wurde nichts geschrieben.\n");
        return 2;
    }
    if (stand == 0) {
        std::printf("FEHLER: --update-stand fehlt (eine Zahl, die mit jeder Veroeffentlichung waechst).\n");
        return 2;
    }
    UpdateManifest m;
    std::string fehler;
    if (!erzeugeManifest(ordner, stand, version, m, &fehler)) {
        std::printf("FEHLER: %s\n", fehler.c_str());
        return 1;
    }
    const std::string text = schreibeManifest(m);
    Signatur sig{};
    if (!signiere(reinterpret_cast<const std::uint8_t*>(text.data()), text.size(), geheim, sig) ||
        !pruefeSignatur(reinterpret_cast<const std::uint8_t*>(text.data()), text.size(), sig.data(), sig.size(), spielSchluessel())) {
        std::printf("FEHLER: Das Unterschreiben ist fehlgeschlagen.\n");
        return 1;
    }
    const std::string listeDatei = ordner + "/paket/manifest.txt", sigDatei = ordner + "/paket/manifest.sig";
    if (!schreibeDatei(listeDatei, text.data(), text.size()) || !schreibeDatei(sigDatei, sig.data(), sig.size())) {
        std::printf("FEHLER: paket\\manifest.txt konnte nicht geschrieben werden.\n");
        return 1;
    }
    // Gegenprobe: so lesen, wie Server und Spiel es tun.
    UpdateQuelle quelle;
    if (!quelle.lade(ordner, &fehler)) {
        std::printf("FEHLER: Das fertige Paket liess sich nicht lesen: %s\n", fehler.c_str());
        return 1;
    }
    std::uint64_t bytes = 0;
    for (const UpdateDatei& d : m.dateien) bytes += d.groesse;
    std::printf("Paket unterschrieben: Stand %llu (%s), %zu Dateien, %.1f MB\n", stand, version.c_str(), m.dateien.size(),
                static_cast<double>(bytes) / (1024.0 * 1024.0));
    std::printf("Liste: %s\n", listeDatei.c_str());
    return 0;
}

} // namespace milly
