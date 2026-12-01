// ENet-Lebenszyklus, Server-Statusabfrage, NetzClient und NetzServer (aus core/net.cpp ausgegliedert).
#include "core/net.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>

namespace milly {

namespace {

int enetNutzer = 0;

} // namespace

// ---------------------------------------------------------------------------
// ENet-Lebenszyklus, Client & Server
// ---------------------------------------------------------------------------

// Seit M5d fragt ein eigener Thread den Server-Status ab: Der Zähler ist deshalb mit einer Sperre geschützt.
std::mutex& enetSperre() {
    static std::mutex sperre;
    return sperre;
}

bool netzInitialisiere() {
    const std::lock_guard<std::mutex> halter(enetSperre());
    if (enetNutzer > 0) {
        ++enetNutzer;
        return true;
    }
    if (enet_initialize() != 0) return false;
    enetNutzer = 1;
    return true;
}

void netzBeende() {
    const std::lock_guard<std::mutex> halter(enetSperre());
    if (enetNutzer <= 0) return;
    if (--enetNutzer == 0) enet_deinitialize();
}

// ---------------------------------------------------------------------------
// Status-Abfrage ohne Beitritt (M5d, Schritt 14.5)
// ---------------------------------------------------------------------------

struct ServerAbfrage::Gemeinsam {
    std::mutex sperre;
    ServerStatus status;
    std::atomic<bool> abbruch{false};
};

namespace {

// Läuft im eigenen Thread: verbinden, fragen, Antwort eintragen, trennen. Höchstens etwa 5 s
// (dazu kommt, falls nötig, das Nachschlagen der Adresse durch das Betriebssystem).
void frageServer(std::shared_ptr<ServerAbfrage::Gemeinsam> g, std::string adresse, std::uint16_t port) {
    using Uhr = std::chrono::steady_clock;
    ServerStatus s;
    s.lage = ServerStatus::Lage::Fragt;
    auto trageEin = [&]() {
        const std::lock_guard<std::mutex> halter(g->sperre);
        g->status = s;
    };
    auto scheitere = [&](const char* grund) {
        s.lage = ServerStatus::Lage::NichtErreichbar;
        s.fehler = grund;
        s.fertig = true;
        trageEin();
    };
    if (!netzInitialisiere()) {
        scheitere("Das Netzwerk konnte nicht gestartet werden.");
        return;
    }
    ENetHost* host = enet_host_create(nullptr, 1, NETZ_KANAL_ANZAHL, 0, 0);
    ENetAddress ziel{};
    ENetPeer* peer = nullptr;
    if (!host) {
        scheitere("Das Netzwerk konnte nicht gestartet werden.");
    } else if (enet_address_set_host(&ziel, adresse.c_str()) != 0) {
        scheitere("Die Adresse wurde nicht gefunden.");
    } else {
        ziel.port = port;
        peer = enet_host_connect(host, &ziel, NETZ_KANAL_ANZAHL, 0);
        if (!peer) scheitere("Die Verbindung konnte nicht gestartet werden.");
    }
    if (peer) {
        const Uhr::time_point start = Uhr::now();
        Uhr::time_point antwortBis = start;
        bool verbunden = false;
        while (!g->abbruch.load()) {
            ENetEvent ev{};
            const int n = enet_host_service(host, &ev, 25);
            const Uhr::time_point jetzt = Uhr::now();
            if (n > 0 && ev.type == ENET_EVENT_TYPE_CONNECT) {
                verbunden = true;
                s.lage = ServerStatus::Lage::Erreichbar;
                s.pingMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(jetzt - start).count());
                trageEin(); // Ping steht schon; die Angaben des Servers folgen
                const std::vector<std::uint8_t> frage = packeStatusAnfrage();
                if (ENetPacket* pkt = enet_packet_create(frage.data(), frage.size(), ENET_PACKET_FLAG_RELIABLE)) {
                    if (enet_peer_send(peer, NETZ_KANAL_ZUVERLAESSIG, pkt) != 0) enet_packet_destroy(pkt);
                }
                enet_host_flush(host);
                antwortBis = jetzt + std::chrono::milliseconds(1500);
            } else if (n > 0 && ev.type == ENET_EVENT_TYPE_RECEIVE) {
                PaketStatusAntwort a;
                const bool gelesen = ev.packet && entpackeStatusAntwort(ev.packet->data, ev.packet->dataLength, a);
                if (ev.packet) enet_packet_destroy(ev.packet);
                if (gelesen) {
                    s.angaben = true;
                    s.version = a.version;
                    s.spieler = a.spieler;
                    s.maxSpieler = a.maxSpieler;
                    s.imSpiel = a.imSpiel;
                    s.allesFrei = a.allesFrei;
                    s.welle = a.welle;
                    break;
                }
            } else if (n > 0 && ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                peer = nullptr;
                if (!verbunden) {
                    s.lage = ServerStatus::Lage::NichtErreichbar;
                    s.fehler = "Der Server antwortet nicht.";
                }
                break;
            }
            if (!verbunden && jetzt - start > std::chrono::seconds(3)) {
                s.lage = ServerStatus::Lage::NichtErreichbar;
                s.fehler = "Der Server antwortet nicht.";
                break;
            }
            // Ein älterer Server kennt die Frage nicht und schweigt: Dann bleibt es bei „erreichbar“ mit Ping.
            if (verbunden && jetzt > antwortBis) break;
        }
        if (peer) enet_peer_disconnect_now(peer, 0);
        enet_host_flush(host);
        s.fertig = true;
        trageEin();
    }
    if (host) enet_host_destroy(host);
    netzBeende();
}

} // namespace

ServerAbfrage::ServerAbfrage() : gemeinsam_(std::make_shared<Gemeinsam>()) {}

ServerAbfrage::~ServerAbfrage() {
    // Der Thread hält seine eigene Kopie des Zeigers und beendet sich nach dem Abbruch selbst.
    gemeinsam_->abbruch.store(true);
}

void ServerAbfrage::starte(const std::string& adresse, std::uint16_t port) {
    gemeinsam_->abbruch.store(true); // eine laufende Abfrage fallen lassen
    gemeinsam_ = std::make_shared<Gemeinsam>();
    gemeinsam_->status.lage = ServerStatus::Lage::Fragt;
    adresse_ = adresse;
    port_ = port;
    std::thread(frageServer, gemeinsam_, adresse, port).detach();
}

ServerStatus ServerAbfrage::status() const {
    const std::lock_guard<std::mutex> halter(gemeinsam_->sperre);
    return gemeinsam_->status;
}

struct NetzClient::Innen {
    ENetHost* host = nullptr;
    ENetPeer* peer = nullptr;
};

NetzClient::NetzClient() : innen_(std::make_unique<Innen>()) {}

NetzClient::~NetzClient() {
    trenne();
}

bool NetzClient::verbinde(const std::string& adresse, std::uint16_t port, std::string* fehler) {
    trenne();
    if (!netzInitialisiere()) {
        if (fehler) *fehler = "ENet konnte nicht initialisiert werden.";
        return false;
    }
    innen_->host = enet_host_create(nullptr, 1, NETZ_KANAL_ANZAHL, 0, 0);
    if (!innen_->host) {
        netzBeende();
        if (fehler) *fehler = "Netzwerk-Client konnte nicht angelegt werden.";
        return false;
    }
    ENetAddress ziel{};
    if (enet_address_set_host(&ziel, adresse.c_str()) != 0) {
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
        if (fehler) *fehler = "Adresse nicht gefunden: " + adresse;
        return false;
    }
    ziel.port = port;
    innen_->peer = enet_host_connect(innen_->host, &ziel, NETZ_KANAL_ANZAHL, 0);
    if (!innen_->peer) {
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
        if (fehler) *fehler = "Verbindung konnte nicht gestartet werden.";
        return false;
    }
    // Schnelleres Erkennen abgebrochener Verbindungen (Timeout ca. 8 s).
    enet_peer_timeout(innen_->peer, 0, 4000, 8000);
    status_ = Status::Verbindet;
    return true;
}

void NetzClient::trenne() {
    if (innen_->peer) {
        enet_peer_disconnect_now(innen_->peer, 0);
        innen_->peer = nullptr;
    }
    if (innen_->host) {
        enet_host_flush(innen_->host);
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
    }
    status_ = Status::Getrennt;
}

int NetzClient::pingMs() const {
    if (!innen_->peer || status_ != Status::Verbunden) return 0;
    return static_cast<int>(innen_->peer->roundTripTime);
}

void NetzClient::aktualisiere(std::vector<Nachricht>& ausgabe) {
    aktualisiereMitWartezeit(ausgabe, 0);
}

void NetzClient::aktualisiereMitWartezeit(std::vector<Nachricht>& ausgabe, int warteMs) {
    ausgabe.clear();
    if (!innen_->host) return;
    ENetEvent ev{};
    int timeout = std::max(warteMs, 0);
    while (enet_host_service(innen_->host, &ev, static_cast<enet_uint32>(timeout)) > 0) {
        timeout = 0; // danach alle wartenden Ereignisse sofort abholen
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            status_ = Status::Verbunden;
            Nachricht n;
            n.art = Nachricht::Art::Verbunden;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            innen_->peer = nullptr;
            status_ = Status::Getrennt;
            Nachricht n;
            n.art = Nachricht::Art::Getrennt;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            if (ev.packet && ev.packet->dataLength >= 1) {
                Nachricht n;
                n.art = Nachricht::Art::Paket;
                n.paketArt = static_cast<PaketArt>(ev.packet->data[0]);
                n.daten.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                ausgabe.push_back(std::move(n));
            }
            enet_packet_destroy(ev.packet);
        }
    }
}

bool NetzClient::sende(const std::vector<std::uint8_t>& daten, bool zuverlaessig) {
    if (!innen_->host || !innen_->peer || status_ != Status::Verbunden || daten.empty()) return false;
    ENetPacket* pkt = enet_packet_create(daten.data(), daten.size(),
                                         zuverlaessig ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (!pkt) return false;
    const int kanal = zuverlaessig ? NETZ_KANAL_ZUVERLAESSIG : NETZ_KANAL_SCHNELL;
    if (enet_peer_send(innen_->peer, static_cast<enet_uint8>(kanal), pkt) != 0) {
        enet_packet_destroy(pkt);
        return false;
    }
    enet_host_flush(innen_->host);
    return true;
}

struct NetzServer::Innen {
    ENetHost* host = nullptr;
    std::map<int, ENetPeer*> clients;
    int naechsteId = 1;
};

NetzServer::NetzServer() : innen_(std::make_unique<Innen>()) {}

NetzServer::~NetzServer() {
    stoppe();
}

bool NetzServer::starte(std::uint16_t port, std::string* fehler) {
    stoppe();
    if (!netzInitialisiere()) {
        if (fehler) *fehler = "ENet konnte nicht initialisiert werden.";
        return false;
    }
    ENetAddress adr{};
    adr.host = ENET_HOST_ANY;
    adr.port = port;
    innen_->host = enet_host_create(&adr, 160, NETZ_KANAL_ANZAHL, 0, 0);
    if (!innen_->host) {
        netzBeende();
        if (fehler) *fehler = "Server konnte Port " + std::to_string(port) + " nicht öffnen (schon belegt?).";
        return false;
    }
    if (port == 0) {
        ENetAddress echt{};
        if (enet_socket_get_address(innen_->host->socket, &echt) == 0 && echt.port > 0) {
            port_ = echt.port;
        } else {
            port_ = innen_->host->address.port;
        }
    } else {
        port_ = port;
    }
    return true;
}

void NetzServer::stoppe() {
    if (innen_->host) {
        for (auto& [id, peer] : innen_->clients) {
            (void)id;
            enet_peer_disconnect_now(peer, 0);
        }
        innen_->clients.clear();
        enet_host_flush(innen_->host);
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
    }
    port_ = 0;
}

bool NetzServer::laeuft() const {
    return innen_->host != nullptr;
}

void NetzServer::aktualisiere(std::vector<Nachricht>& ausgabe) {
    aktualisiereMitWartezeit(ausgabe, 0);
}

void NetzServer::aktualisiereMitWartezeit(std::vector<Nachricht>& ausgabe, int warteMs) {
    ausgabe.clear();
    if (!innen_->host) return;
    ENetEvent ev{};
    int timeout = std::max(warteMs, 0);
    while (enet_host_service(innen_->host, &ev, static_cast<enet_uint32>(timeout)) > 0) {
        timeout = 0; // danach alle wartenden Ereignisse sofort ohne Wartezeit abholen
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            const int id = innen_->naechsteId++;
            ev.peer->data = reinterpret_cast<void*>(static_cast<std::intptr_t>(id));
            enet_peer_timeout(ev.peer, 0, 4000, 10000);
            innen_->clients[id] = ev.peer;
            Nachricht n;
            n.art = Nachricht::Art::Verbunden;
            n.clientId = id;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            const int id = static_cast<int>(reinterpret_cast<std::intptr_t>(ev.peer->data));
            innen_->clients.erase(id);
            ev.peer->data = nullptr;
            Nachricht n;
            n.art = Nachricht::Art::Getrennt;
            n.clientId = id;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            const int id = static_cast<int>(reinterpret_cast<std::intptr_t>(ev.peer->data));
            if (ev.packet && ev.packet->dataLength >= 1) {
                Nachricht n;
                n.art = Nachricht::Art::Paket;
                n.clientId = id;
                n.paketArt = static_cast<PaketArt>(ev.packet->data[0]);
                n.daten.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                ausgabe.push_back(std::move(n));
            }
            enet_packet_destroy(ev.packet);
        }
    }
}

bool NetzServer::sendeAn(int clientId, const std::vector<std::uint8_t>& daten, bool zuverlaessig) {
    if (!innen_->host || daten.empty()) return false;
    const auto it = innen_->clients.find(clientId);
    if (it == innen_->clients.end()) return false;
    ENetPacket* pkt = enet_packet_create(daten.data(), daten.size(),
                                         zuverlaessig ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (!pkt) return false;
    const int kanal = zuverlaessig ? NETZ_KANAL_ZUVERLAESSIG : NETZ_KANAL_SCHNELL;
    if (enet_peer_send(it->second, static_cast<enet_uint8>(kanal), pkt) != 0) {
        enet_packet_destroy(pkt);
        return false;
    }
    return true;
}

void NetzServer::flushe() {
    if (innen_->host) enet_host_flush(innen_->host);
}

void NetzServer::trenneClient(int clientId) {
    const auto it = innen_->clients.find(clientId);
    if (it == innen_->clients.end()) return;
    enet_peer_disconnect_later(it->second, 0);
}

int NetzServer::pingMs(int clientId) const {
    const auto it = innen_->clients.find(clientId);
    if (it == innen_->clients.end()) return 0;
    return static_cast<int>(it->second->roundTripTime);
}

} // namespace milly
