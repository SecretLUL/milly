// ENet lifecycle, server status query, NetClient, and NetServer (split from core/net.cpp).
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

int enetUsers = 0;

} // namespace

// ---------------------------------------------------------------------------
// ENet lifecycle, Client & Server
// ---------------------------------------------------------------------------

// Since M5d a dedicated thread queries server status: the counter is therefore protected by a mutex.
std::mutex& enetMutex() {
    static std::mutex mtx;
    return mtx;
}

bool netInit() {
    const std::lock_guard<std::mutex> lock(enetMutex());
    if (enetUsers > 0) {
        ++enetUsers;
        return true;
    }
    if (enet_initialize() != 0) return false;
    enetUsers = 1;
    return true;
}

void netShutdown() {
    const std::lock_guard<std::mutex> lock(enetMutex());
    if (enetUsers <= 0) return;
    if (--enetUsers == 0) enet_deinitialize();
}

// ---------------------------------------------------------------------------
// Status query without joining (M5d, step 14.5)
// ---------------------------------------------------------------------------

struct ServerQuery::Shared {
    std::mutex mtx;
    ServerStatus status;
    std::atomic<bool> cancel{false};
};

namespace {

// Runs in its own thread: connect, query, record response, disconnect. At most ~5 s
// (plus OS address resolution if needed).
void queryServer(std::shared_ptr<ServerQuery::Shared> g, std::string address, std::uint16_t port) {
    using Clock = std::chrono::steady_clock;
    ServerStatus s;
    s.state = ServerStatus::State::Querying;
    auto publish = [&]() {
        const std::lock_guard<std::mutex> lock(g->mtx);
        g->status = s;
    };
    auto fail = [&](const char* reason) {
        s.state = ServerStatus::State::Unreachable;
        s.error = reason;
        s.done = true;
        publish();
    };
    if (!netInit()) {
        fail("Could not start the network.");
        return;
    }
    ENetHost* host = enet_host_create(nullptr, 1, NET_CHANNEL_COUNT, 0, 0);
    ENetAddress dest{};
    ENetPeer* peer = nullptr;
    if (!host) {
        fail("Could not start the network.");
    } else if (enet_address_set_host(&dest, address.c_str()) != 0) {
        fail("Address not found.");
    } else {
        dest.port = port;
        peer = enet_host_connect(host, &dest, NET_CHANNEL_COUNT, 0);
        if (!peer) fail("Could not initiate connection.");
    }
    if (peer) {
        const Clock::time_point start = Clock::now();
        Clock::time_point replyUntil = start;
        bool connected = false;
        while (!g->cancel.load()) {
            ENetEvent ev{};
            const int n = enet_host_service(host, &ev, 25);
            const Clock::time_point now = Clock::now();
            if (n > 0 && ev.type == ENET_EVENT_TYPE_CONNECT) {
                connected = true;
                s.state = ServerStatus::State::Reachable;
                s.pingMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count());
                publish(); // Ping is already known; server info follows
                const std::vector<std::uint8_t> req = packStatusRequest();
                if (ENetPacket* pkt = enet_packet_create(req.data(), req.size(), ENET_PACKET_FLAG_RELIABLE)) {
                    if (enet_peer_send(peer, NET_CHANNEL_RELIABLE, pkt) != 0) enet_packet_destroy(pkt);
                }
                enet_host_flush(host);
                replyUntil = now + std::chrono::milliseconds(1500);
            } else if (n > 0 && ev.type == ENET_EVENT_TYPE_RECEIVE) {
                PacketStatusResponse r;
                const bool parsed = ev.packet && unpackStatusResponse(ev.packet->data, ev.packet->dataLength, r);
                if (ev.packet) enet_packet_destroy(ev.packet);
                if (parsed) {
                    s.hasInfo = true;
                    s.version = r.version;
                    s.players = r.players;
                    s.maxPlayers = r.maxPlayers;
                    s.inGame = r.inGame;
                    s.openMode = r.openMode;
                    s.wave = r.wave;
                    break;
                }
            } else if (n > 0 && ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                peer = nullptr;
                if (!connected) {
                    s.state = ServerStatus::State::Unreachable;
                    s.error = "Server is not responding.";
                }
                break;
            }
            if (!connected && now - start > std::chrono::seconds(3)) {
                s.state = ServerStatus::State::Unreachable;
                s.error = "Server is not responding.";
                break;
            }
            // An older server does not know the query and stays silent: remains "reachable" with ping.
            if (connected && now > replyUntil) break;
        }
        if (peer) enet_peer_disconnect_now(peer, 0);
        enet_host_flush(host);
        s.done = true;
        publish();
    }
    if (host) enet_host_destroy(host);
    netShutdown();
}

} // namespace

ServerQuery::ServerQuery() : shared_(std::make_shared<Shared>()) {}

ServerQuery::~ServerQuery() {
    // The thread holds its own copy of the pointer and exits on its own after cancellation.
    shared_->cancel.store(true);
}

void ServerQuery::start(const std::string& address, std::uint16_t port) {
    shared_->cancel.store(true); // drop any running query
    shared_ = std::make_shared<Shared>();
    shared_->status.state = ServerStatus::State::Querying;
    address_ = address;
    port_ = port;
    std::thread(queryServer, shared_, address, port).detach();
}

ServerStatus ServerQuery::status() const {
    const std::lock_guard<std::mutex> lock(shared_->mtx);
    return shared_->status;
}

struct NetClient::Impl {
    ENetHost* host = nullptr;
    ENetPeer* peer = nullptr;
};

NetClient::NetClient() : impl_(std::make_unique<Impl>()) {}

NetClient::~NetClient() {
    disconnect();
}

bool NetClient::connect(const std::string& address, std::uint16_t port, std::string* error) {
    disconnect();
    if (!netInit()) {
        if (error) *error = "Could not initialize ENet.";
        return false;
    }
    impl_->host = enet_host_create(nullptr, 1, NET_CHANNEL_COUNT, 0, 0);
    if (!impl_->host) {
        netShutdown();
        if (error) *error = "Could not create network client.";
        return false;
    }
    ENetAddress dest{};
    if (enet_address_set_host(&dest, address.c_str()) != 0) {
        enet_host_destroy(impl_->host);
        impl_->host = nullptr;
        netShutdown();
        if (error) *error = "Address not found: " + address;
        return false;
    }
    dest.port = port;
    impl_->peer = enet_host_connect(impl_->host, &dest, NET_CHANNEL_COUNT, 0);
    if (!impl_->peer) {
        enet_host_destroy(impl_->host);
        impl_->host = nullptr;
        netShutdown();
        if (error) *error = "Could not initiate connection.";
        return false;
    }
    // Faster detection of dropped connections (timeout ~8 s).
    enet_peer_timeout(impl_->peer, 0, 4000, 8000);
    status_ = Status::Connecting;
    return true;
}

void NetClient::disconnect() {
    if (impl_->peer) {
        enet_peer_disconnect_now(impl_->peer, 0);
        impl_->peer = nullptr;
    }
    if (impl_->host) {
        enet_host_flush(impl_->host);
        enet_host_destroy(impl_->host);
        impl_->host = nullptr;
        netShutdown();
    }
    status_ = Status::Disconnected;
}

int NetClient::pingMs() const {
    if (!impl_->peer || status_ != Status::Connected) return 0;
    return static_cast<int>(impl_->peer->roundTripTime);
}

void NetClient::poll(std::vector<Message>& out) {
    pollWait(out, 0);
}

void NetClient::pollWait(std::vector<Message>& out, int waitMs) {
    out.clear();
    if (!impl_->host) return;
    ENetEvent ev{};
    int timeout = std::max(waitMs, 0);
    while (enet_host_service(impl_->host, &ev, static_cast<enet_uint32>(timeout)) > 0) {
        timeout = 0; // drain all remaining pending events immediately
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            status_ = Status::Connected;
            Message m;
            m.kind = Message::Kind::Connected;
            out.push_back(std::move(m));
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            impl_->peer = nullptr;
            status_ = Status::Disconnected;
            Message m;
            m.kind = Message::Kind::Disconnected;
            out.push_back(std::move(m));
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            if (ev.packet && ev.packet->dataLength >= 1) {
                Message m;
                m.kind = Message::Kind::Packet;
                m.packetKind = static_cast<PacketKind>(ev.packet->data[0]);
                m.data.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                out.push_back(std::move(m));
            }
            enet_packet_destroy(ev.packet);
        }
    }
}

bool NetClient::send(const std::vector<std::uint8_t>& data, bool reliable) {
    if (!impl_->host || !impl_->peer || status_ != Status::Connected || data.empty()) return false;
    ENetPacket* pkt = enet_packet_create(data.data(), data.size(),
                                         reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (!pkt) return false;
    const int channel = reliable ? NET_CHANNEL_RELIABLE : NET_CHANNEL_FAST;
    if (enet_peer_send(impl_->peer, static_cast<enet_uint8>(channel), pkt) != 0) {
        enet_packet_destroy(pkt);
        return false;
    }
    enet_host_flush(impl_->host);
    return true;
}

struct NetServer::Impl {
    ENetHost* host = nullptr;
    std::map<int, ENetPeer*> clients;
    int nextId = 1;
};

NetServer::NetServer() : impl_(std::make_unique<Impl>()) {}

NetServer::~NetServer() {
    stop();
}

bool NetServer::start(std::uint16_t port, std::string* error) {
    stop();
    if (!netInit()) {
        if (error) *error = "Could not initialize ENet.";
        return false;
    }
    ENetAddress addr{};
    addr.host = ENET_HOST_ANY;
    addr.port = port;
    impl_->host = enet_host_create(&addr, 160, NET_CHANNEL_COUNT, 0, 0);
    if (!impl_->host) {
        netShutdown();
        if (error) *error = "Server could not open port " + std::to_string(port) + " (already in use?).";
        return false;
    }
    if (port == 0) {
        ENetAddress actual{};
        if (enet_socket_get_address(impl_->host->socket, &actual) == 0 && actual.port > 0) {
            port_ = actual.port;
        } else {
            port_ = impl_->host->address.port;
        }
    } else {
        port_ = port;
    }
    return true;
}

void NetServer::stop() {
    if (impl_->host) {
        for (auto& [id, peer] : impl_->clients) {
            (void)id;
            enet_peer_disconnect_now(peer, 0);
        }
        impl_->clients.clear();
        enet_host_flush(impl_->host);
        enet_host_destroy(impl_->host);
        impl_->host = nullptr;
        netShutdown();
    }
    port_ = 0;
}

bool NetServer::running() const {
    return impl_->host != nullptr;
}

void NetServer::poll(std::vector<Message>& out) {
    pollWait(out, 0);
}

void NetServer::pollWait(std::vector<Message>& out, int waitMs) {
    out.clear();
    if (!impl_->host) return;
    ENetEvent ev{};
    int timeout = std::max(waitMs, 0);
    while (enet_host_service(impl_->host, &ev, static_cast<enet_uint32>(timeout)) > 0) {
        timeout = 0; // drain all remaining pending events immediately without waiting
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            const int id = impl_->nextId++;
            ev.peer->data = reinterpret_cast<void*>(static_cast<std::intptr_t>(id));
            enet_peer_timeout(ev.peer, 0, 4000, 10000);
            impl_->clients[id] = ev.peer;
            Message m;
            m.kind = Message::Kind::Connected;
            m.clientId = id;
            out.push_back(std::move(m));
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            const int id = static_cast<int>(reinterpret_cast<std::intptr_t>(ev.peer->data));
            impl_->clients.erase(id);
            ev.peer->data = nullptr;
            Message m;
            m.kind = Message::Kind::Disconnected;
            m.clientId = id;
            out.push_back(std::move(m));
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            const int id = static_cast<int>(reinterpret_cast<std::intptr_t>(ev.peer->data));
            if (ev.packet && ev.packet->dataLength >= 1) {
                Message m;
                m.kind = Message::Kind::Packet;
                m.clientId = id;
                m.packetKind = static_cast<PacketKind>(ev.packet->data[0]);
                m.data.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                out.push_back(std::move(m));
            }
            enet_packet_destroy(ev.packet);
        }
    }
}

bool NetServer::sendTo(int clientId, const std::vector<std::uint8_t>& data, bool reliable) {
    if (!impl_->host || data.empty()) return false;
    const auto it = impl_->clients.find(clientId);
    if (it == impl_->clients.end()) return false;
    ENetPacket* pkt = enet_packet_create(data.data(), data.size(),
                                         reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (!pkt) return false;
    const int channel = reliable ? NET_CHANNEL_RELIABLE : NET_CHANNEL_FAST;
    if (enet_peer_send(it->second, static_cast<enet_uint8>(channel), pkt) != 0) {
        enet_packet_destroy(pkt);
        return false;
    }
    return true;
}

void NetServer::flush() {
    if (impl_->host) enet_host_flush(impl_->host);
}

void NetServer::disconnectClient(int clientId) {
    const auto it = impl_->clients.find(clientId);
    if (it == impl_->clients.end()) return;
    enet_peer_disconnect_later(it->second, 0);
}

int NetServer::pingMs(int clientId) const {
    const auto it = impl_->clients.find(clientId);
    if (it == impl_->clients.end()) return 0;
    return static_cast<int>(it->second->roundTripTime);
}

} // namespace milly
