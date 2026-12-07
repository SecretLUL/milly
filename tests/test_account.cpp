// Tests for the account system, PBKDF2-HMAC-SHA256, HTTP API, anti-cheat loadouts,
// and parallel online solo & co-op rooms (M6). Runs on Windows and Linux.
#include "core/build.h"
#include "core/account.h"
#include "core/account_api.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/update.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace milly;

namespace {

std::shared_ptr<const Values> loadTestValues() {
    std::string err;
    const std::string path = std::string(MILLY_SOURCE_DIR) + "/config";
    auto w = loadValues(path, &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    return std::make_shared<const Values>(*w);
}

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) {
        const auto t = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() / (std::string("milly_") + name + "_" + std::to_string(t));
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

// Simple HTTP/1.1 client for localhost tests (works on Windows and Linux).
struct TestHttpReply {
    int status = 0;
    std::string body;
};

TestHttpReply testHttp(std::uint16_t port, const std::string& method, const std::string& path,
                       const std::string& body = {}, const std::string& token = {}) {
    TestHttpReply res;
    REQUIRE(netInit());
#ifdef _WIN32
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s != INVALID_SOCKET);
#else
    int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s >= 0);
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    REQUIRE(::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);

    std::string req = method + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n";
    if (!token.empty()) req += "Authorization: Bearer " + token + "\r\n";
    req += "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;

    std::size_t sent = 0;
    while (sent < req.size()) {
        const int n = static_cast<int>(::send(s, req.data() + sent, static_cast<int>(req.size() - sent), 0));
        REQUIRE(n > 0);
        sent += static_cast<std::size_t>(n);
    }

    std::string raw;
    char buf[2048];
    for (;;) {
        const int n = static_cast<int>(::recv(s, buf, sizeof buf, 0));
        if (n <= 0) break;
        raw.append(buf, static_cast<std::size_t>(n));
    }
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
    netShutdown();

    const std::size_t sp = raw.find(' ');
    if (sp != std::string::npos) res.status = std::atoi(raw.c_str() + sp + 1);
    const std::size_t sep = raw.find("\r\n\r\n");
    if (sep != std::string::npos) res.body = raw.substr(sep + 4);
    return res;
}

} // namespace

TEST_CASE("Account: HMAC-SHA256 and PBKDF2-HMAC-SHA256 match standard test vectors") {
    // RFC 4231 Test Case 2: key = "Jefe", data = "what do ya want for nothing?"
    const std::string key = "Jefe";
    const std::string data = "what do ya want for nothing?";
    const Sha256Digest mac = hmacSha256(key.data(), key.size(), data.data(), data.size());
    CHECK(toHex(mac.data(), mac.size()) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");

    // PBKDF2-HMAC-SHA256 standard vector: password="password", salt="salt", c=1, dkLen=32
    const std::string salt = "salt";
    const Sha256Digest dk1 = pbkdf2HmacSha256("password", reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), 1);
    CHECK(toHex(dk1.data(), dk1.size()) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");

    // c=2
    const Sha256Digest dk2 = pbkdf2HmacSha256("password", reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), 2);
    CHECK(toHex(dk2.data(), dk2.size()) == "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");

    // c=4096
    const Sha256Digest dk4096 = pbkdf2HmacSha256("password", reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), 4096);
    CHECK(toHex(dk4096.data(), dk4096.size()) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
}

TEST_CASE("Account: validation, registration, login, token, rate limit, and anti-cheat loadout") {
    TempDir tmp("account_unit");
    auto values = loadTestValues();
    // 2000 rounds in unit test for fast runtime (in production: 210,000).
    AccountStore store(tmp.path.string(), values, 2000);
    std::string err;
    REQUIRE(store.init(&err));

    CHECK_FALSE(isUsernameValid("ab"));
    CHECK_FALSE(isUsernameValid("../hack"));
    CHECK_FALSE(isUsernameValid("ammar nashar"));
    CHECK(isUsernameValid("Ammar_99"));
    CHECK(normalizeUsername("Ammar_99") == "ammar_99");
    CHECK_FALSE(isPasswordValid("short"));
    CHECK(isPasswordValid("SecretPassword123"));

    // Register + duplicate name (different case) rejected.
    std::string token1, name1;
    REQUIRE(store.registerAccount("Ammar", "StrongPassword1!", "1.2.3.4", &token1, &name1, &err));
    CHECK(name1 == "Ammar");
    CHECK_FALSE(token1.empty());
    CHECK_FALSE(store.registerAccount("ammar", "OtherPassword2!", "1.2.3.5", nullptr, nullptr, &err));

    // Token verification & logout.
    std::string aid, display;
    REQUIRE(store.validateToken(token1, &aid, &display));
    CHECK(aid == "ammar");
    CHECK(display == "Ammar");
    REQUIRE(store.logout(token1));
    CHECK_FALSE(store.validateToken(token1, &aid, &display));

    // Wrong login fails, right login returns a new token.
    CHECK_FALSE(store.login("Ammar", "WrongPassword", "1.2.3.4", nullptr, nullptr, &err));
    std::string token2;
    REQUIRE(store.login("ammar", "StrongPassword1!", "1.2.3.4", &token2, &display, &err));
    CHECK(display == "Ammar");
    CHECK(store.validateToken(token2, &aid, &display));

    // Anti-cheat: level 1 account tries to save locked shotgun (Lv 10) + locked smoke + locked perk "tough".
    BuildStore cheatBuild;
    cheatBuild.current.primary = WeaponClass::Shotgun;
    cheatBuild.current.smoke = true;
    cheatBuild.current.perks[2] = "tough";
    BuildStore clean;
    REQUIRE(store.saveBuilds("ammar", cheatBuild, &clean, &err));
    CHECK(clean.current.primary == WeaponClass::AssaultRifle); // reset to unlocked M4A1
    CHECK_FALSE(clean.current.smoke);
    CHECK(clean.current.perks[2].empty());

    // Player profile (30.11.2026): server strips locked, wrong-slot, and unknown items and
    // keeps unlocked ones - both on save and on next profile load.
    BuildStore cheatAppearance;
    cheatAppearance.appearance.skin = "skin_vex";               // locked (3 VEX wins)
    cheatAppearance.appearance.head = "face_sunglasses";        // belongs in "face" slot
    cheatAppearance.appearance.back = "does_not_exist";         // unknown
    cheatAppearance.appearance.picture = "picture_crosshair";   // unlocked
    cheatAppearance.appearance.banner = "banner_woodland";      // unlocked
    REQUIRE(store.saveBuilds("ammar", cheatAppearance, &clean, &err));
    CHECK(clean.appearance.skin.empty());
    CHECK(clean.appearance.head.empty());
    CHECK(clean.appearance.back.empty());
    CHECK(clean.appearance.picture == "picture_crosshair");
    CHECK(clean.appearance.banner == "banner_woodland");
    AccountProfile profileAfter;
    REQUIRE(store.loadProfile("ammar", &profileAfter, &err));
    CHECK(profileAfter.builds.appearance == clean.appearance);

    // One-time ticket: redeemable exactly once.
    std::string ticket;
    REQUIRE(store.createGameTicket("ammar", GameModeRequest::Solo, true, {}, &ticket, &err));
    GameTicketData td;
    REQUIRE(store.redeemGameTicket(ticket, &td));
    CHECK(td.accountId == "ammar");
    CHECK(td.mode == GameModeRequest::Solo);
    CHECK_FALSE(store.redeemGameTicket(ticket, &td));

    // Rate limit blocks after 10 failed attempts.
    for (int i = 0; i < 10; ++i) {
        (void)store.login("Ammar", "Wrong12345", "9.9.9.9", nullptr, nullptr, &err);
    }
    CHECK_FALSE(store.login("Ammar", "StrongPassword1!", "9.9.9.9", nullptr, nullptr, &err));
    CHECK(err.find("Too many") != std::string::npos);
}

TEST_CASE("Account API & multi-room server: parallel online solo + co-op, ticket required & server progress") {
    TempDir tmp("account_e2e");
    auto values = loadTestValues();
    auto accounts = std::make_shared<AccountStore>(tmp.path.string(), values, 2000);
    std::string err;
    REQUIRE(accounts->init(&err));

    CoopServer server(values, false, accounts);
    REQUIRE(server.start(0, &err));
    const std::uint16_t udpPort = server.port();

    AccountApiServer api(accounts, &server, values, udpPort);
    REQUIRE(api.start("127.0.0.1", 0, &err));
    const std::uint16_t apiPort = api.port();

    // 1. Healthcheck & registration of two players via HTTP API.
    const auto health = testHttp(apiPort, "GET", "/api/health");
    CHECK(health.status == 200);
    CHECK(health.body.find("\"ok\":true") != std::string::npos);

    const auto reg1 = testHttp(apiPort, "POST", "/api/register",
                               "{\"name\":\"Ammar\",\"password\":\"Secret1234!\"}");
    REQUIRE(reg1.status == 200);
    std::unordered_map<std::string, std::string> f1;
    REQUIRE(jsonParseFlat(reg1.body, f1));
    const std::string tok1 = f1["token"];
    REQUIRE_FALSE(tok1.empty());

    const auto reg2 = testHttp(apiPort, "POST", "/api/register",
                               "{\"name\":\"Friend\",\"password\":\"Secret5678!\"}");
    REQUIRE(reg2.status == 200);
    std::unordered_map<std::string, std::string> f2;
    REQUIRE(jsonParseFlat(reg2.body, f2));
    const std::string tok2 = f2["token"];
    REQUIRE_FALSE(tok2.empty());

    // 2. Unauthenticated UDP client without ticket is rejected!
    {
        NetClient unauth;
        REQUIRE(unauth.connect("127.0.0.1", udpPort, &err));
        bool rejected = false;
        bool helloSent = false;
        for (int i = 0; i < 80 && !rejected; ++i) {
            server.step();
            std::vector<NetClient::Message> msgs;
            unauth.poll(msgs);
            for (const auto& m : msgs) {
                if (m.kind == NetClient::Message::Kind::Connected && !helloSent) {
                    PacketHello h;
                    h.name = "Hacker";
                    unauth.send(packHello(h), true);
                    helloSent = true;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome) {
                    PacketWelcome w;
                    REQUIRE(unpackWelcome(m.data.data(), m.data.size(), w));
                    CHECK_FALSE(w.accepted);
                    rejected = true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(rejected);
        unauth.disconnect();
    }

    // 3. Player 1 gets a solo ticket, Player 2 gets a co-op create ticket -> BOTH play simultaneously!
    const auto t1Res = testHttp(apiPort, "POST", "/api/ticket", "{\"mode\":\"solo\"}", tok1);
    REQUIRE(t1Res.status == 200);
    std::unordered_map<std::string, std::string> tf1;
    REQUIRE(jsonParseFlat(t1Res.body, tf1));

    const auto t2Res = testHttp(apiPort, "POST", "/api/ticket", "{\"mode\":\"coop_create\",\"private\":\"0\"}", tok2);
    REQUIRE(t2Res.status == 200);
    std::unordered_map<std::string, std::string> tf2;
    REQUIRE(jsonParseFlat(t2Res.body, tf2));

    NetClient cSolo, cCoop;
    REQUIRE(cSolo.connect("127.0.0.1", udpPort, &err));
    REQUIRE(cCoop.connect("127.0.0.1", udpPort, &err));

    bool soloStarted = false, soloSyncReceived = false, coopInLobby = false;
    bool soloHello = false, coopHello = false;
    std::string coopCode;
    for (int i = 0; i < 120 && !(soloStarted && soloSyncReceived && coopInLobby); ++i) {
        server.step();
        std::vector<NetClient::Message> m1, m2;
        cSolo.poll(m1);
        for (const auto& m : m1) {
            if (m.kind == NetClient::Message::Kind::Connected && !soloHello) {
                PacketHello h;
                h.ticket = tf1["ticket"];
                cSolo.send(packHello(h), true);
                soloHello = true;
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::RoundStart) {
                PacketRoundStart rs;
                REQUIRE(unpackRoundStart(m.data.data(), m.data.size(), rs));
                CHECK(rs.isSolo);
                soloStarted = true;
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::ProgressSync) {
                soloSyncReceived = true;
            }
        }
        cCoop.poll(m2);
        for (const auto& m : m2) {
            if (m.kind == NetClient::Message::Kind::Connected && !coopHello) {
                PacketHello h;
                h.ticket = tf2["ticket"];
                cCoop.send(packHello(h), true);
                coopHello = true;
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome) {
                PacketWelcome w;
                REQUIRE(unpackWelcome(m.data.data(), m.data.size(), w));
                CHECK(w.accepted);
                CHECK_FALSE(w.isSolo);
                CHECK(w.withAccount);
                coopCode = w.roomCode;
                coopInLobby = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(soloStarted);
    CHECK(soloSyncReceived);
    CHECK(coopInLobby);
    CHECK(server.roomCount() == 2); // 2 parallel rooms active (Solo + Co-op)!

    // 4. GET /api/rooms shows the public co-op room (but NOT the private solo room!).
    const auto roomsRes = testHttp(apiPort, "GET", "/api/rooms", {}, tok1);
    REQUIRE(roomsRes.status == 200);
    CHECK(roomsRes.body.find(coopCode) != std::string::npos);
    CHECK(roomsRes.body.find("SOLO") == std::string::npos);

    // During an active round the server cleanly rejects renaming (409).
    CHECK(testHttp(apiPort, "POST", "/api/name", "{\"name\":\"SecretLUL\"}", tok1).status == 409);

    // 5. Pause online solo and end the round cleanly on the server.
    PacketLobbyAction pauseOn;
    pauseOn.setPaused = true;
    pauseOn.paused = true;
    cSolo.send(packLobbyAction(pauseOn), true);
    for (int i = 0; i < 15; ++i) {
        server.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    PacketLobbyAction endRound;
    endRound.endRound = true;
    cSolo.send(packLobbyAction(endRound), true);
    bool endSync = false;
    for (int i = 0; i < 60 && !endSync; ++i) {
        server.step();
        std::vector<NetClient::Message> m1;
        cSolo.poll(m1);
        for (const auto& m : m1) {
            if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::ProgressSync) {
                PacketProgressSync fs;
                if (unpackProgressSync(m.data.data(), m.data.size(), fs) && fs.roundEnded) {
                    endSync = true;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(endSync);

    cSolo.disconnect();
    for (int i = 0; i < 15; ++i) {
        server.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }

    // 6. Outside a round: change account name via POST /api/name (duplicate rejected, new name works & new token).
    const auto dupName = testHttp(apiPort, "POST", "/api/name", "{\"name\":\"Friend\"}", tok1);
    CHECK(dupName.status == 409);
    const auto newName = testHttp(apiPort, "POST", "/api/name", "{\"name\":\"SecretLUL\"}", tok1);
    REQUIRE(newName.status == 200);
    std::unordered_map<std::string, std::string> nf;
    REQUIRE(jsonParseFlat(newName.body, nf));
    CHECK(nf["name"] == "SecretLUL");
    REQUIRE_FALSE(nf["token"].empty());
    CHECK(testHttp(apiPort, "GET", "/api/profile", {}, tok1).status == 401);
    const auto newProfile = testHttp(apiPort, "GET", "/api/profile", {}, nf["token"]);
    REQUIRE(newProfile.status == 200);
    CHECK(newProfile.body.find("\"name\":\"SecretLUL\"") != std::string::npos);

    cCoop.disconnect();
    api.stop();
    server.stop();
}

// Online solo, "Play again" from the summary screen (24.11.2026, Ammar: "I died, pressed play again
// and now I'm stuck in spawn. I can't move and can reload forever").
// The game counts its inputs and restarts at 1 on every new round. Between clicking "Play again" and
// the "Round started" message, it still sends a few inputs with the high sequence numbers of the old round.
// If those arrived at the server after the restart, it treated them as the latest state and discarded all
// inputs of the new round as "stale": the character stood still until the new count caught up to the old one.
TEST_CASE("Online solo: after Play Again the server accepts new round inputs even when sequence resets") {
    TempDir tmp("account_again");
    // For the test: prep time is long (no enemies interfere), and own frag grenade is lethal.
    // This reliably ends the round: hold grenade in hand until it detonates.
    Values modified = *loadTestValues();
    modified.waves.prepTime = 3600.0f;
    modified.frag.damage = 100000.0f;
    const auto values = std::make_shared<const Values>(modified);
    auto accounts = std::make_shared<AccountStore>(tmp.path.string(), values, 2000);
    std::string err;
    REQUIRE(accounts->init(&err));
    CoopServer server(values, false, accounts);
    REQUIRE(server.start(0, &err));
    AccountApiServer api(accounts, &server, values, server.port());
    REQUIRE(api.start("127.0.0.1", 0, &err));

    const auto reg = testHttp(api.port(), "POST", "/api/register", "{\"name\":\"Ammar\",\"password\":\"Secret1234!\"}");
    REQUIRE(reg.status == 200);
    std::unordered_map<std::string, std::string> rf, tf;
    REQUIRE(jsonParseFlat(reg.body, rf));
    const auto ticket = testHttp(api.port(), "POST", "/api/ticket", "{\"mode\":\"solo\"}", rf["token"]);
    REQUIRE(ticket.status == 200);
    REQUIRE(jsonParseFlat(ticket.body, tf));

    NetClient client;
    REQUIRE(client.connect("127.0.0.1", server.port(), &err));

    int roundStarts = 0;
    bool helloSent = false;
    std::uint32_t acked = 0; // from last snapshot: up to which input the server simulated
    WavePhase snapPhase = WavePhase::Off; // from last snapshot: phase the game sees
    int roundEndedSync = 0;               // how many times the server reported "round booked"
    bool roundOverReceived = false;       // EventKind::RoundOver arrived at client
    auto pollClient = [&]() {
        std::vector<NetClient::Message> msgs;
        client.poll(msgs);
        for (const auto& m : msgs) {
            if (m.kind == NetClient::Message::Kind::Connected && !helloSent) {
                PacketHello h;
                h.ticket = tf["ticket"];
                client.send(packHello(h), true);
                helloSent = true;
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::RoundStart) {
                ++roundStarts;
                acked = 0;
                snapPhase = WavePhase::Off;
                roundOverReceived = false;
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Snapshot) {
                PacketSnapshot sn;
                if (unpackSnapshot(m.data.data(), m.data.size(), sn)) {
                    acked = sn.ackedSeq;
                    snapPhase = sn.waves.phase;
                }
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::ProgressSync) {
                PacketProgressSync fs;
                if (unpackProgressSync(m.data.data(), m.data.size(), fs) && fs.roundEnded) ++roundEndedSync;
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::EventPacket) {
                PacketEvents ep;
                if (unpackEvent(m.data.data(), m.data.size(), ep)) {
                    for (const Event& e : ep.events) roundOverReceived = roundOverReceived || e.kind == EventKind::RoundOver;
                }
            }
        }
    };
    // One tick: client sends (at most) one input, server steps one tick, client reads reply.
    auto tick = [&](std::uint32_t seq, std::uint32_t buttons) {
        if (seq > 0) {
            PacketClientInput ce;
            ce.seq = seq;
            ce.input.buttons = buttons;
            client.send(packClientInput(ce), false);
        }
        pollClient(); // actually flushes the packet
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        pollClient();
    };
    auto pos = [&]() {
        REQUIRE(server.game() != nullptr);
        return server.game()->stateForPlayer(0).player.pos;
    };
    auto phase = [&]() { return server.game() ? server.game()->state().waves.phase : WavePhase::End; };
    auto waitForRound = [&](int number) {
        for (int i = 0; i < 400 && roundStarts < number; ++i) tick(0, 0);
        REQUIRE(roundStarts == number);
    };
    // Walks 240 ticks (4 s) forward, counting from `firstSeq`. Returns how far the character moving on the server.
    auto walk = [&](std::uint32_t firstSeq) {
        const Vec3 start = pos();
        for (std::uint32_t i = 0; i < 240; ++i) tick(firstSeq + i, BTN_FORWARD);
        return length(pos() - start);
    };
    // Character dies (own grenade), summary opens, player presses "Play again". Afterward
    // `stragglers` inputs with old-round sequence numbers still arrive.
    auto playAgain = [&](std::uint32_t nextOldSeq, int stragglers) {
        for (int i = 0; i < 2400 && phase() != WavePhase::End; ++i) tick(nextOldSeq++, BTN_GRENADE);
        REQUIRE(phase() == WavePhase::End);
        for (int i = 0; i < 20; ++i) tick(nextOldSeq++, 0); // summary is open, game keeps sending
        PacketLobbyAction neu;
        neu.start = true;
        client.send(packLobbyAction(neu), true);
        tick(0, 0); // server starts the new round
        for (int i = 0; i < stragglers; ++i) tick(nextOldSeq++, 0);
        return nextOldSeq;
    };

    // Round 1: normal. Character walks, and server acknowledges inputs.
    waitForRound(1);
    const float dist1 = walk(1);
    CHECK(dist1 > 2.0f);
    CHECK(acked > 200);
    CHECK(acked <= 240);

    // "Play again", three stragglers, and the game restarts counting at 1 (as the real game does).
    playAgain(241, 3);
    waitForRound(2);
    REQUIRE(phase() != WavePhase::End);
    const float dist2 = walk(1);
    MESSAGE("Online solo after Play Again: round 1 " << dist1 << " m in 4 s, round 2 " << dist2
                                                     << " m, acked up to input " << acked);
    CHECK(dist2 > 2.0f);   // before fix: 0 m
    CHECK(acked > 200);    // server processes inputs of the new round ...
    CHECK(acked <= 240);   // ... and no longer an old-round sequence number

    // Another "Play again", this time without stragglers: must also work.
    playAgain(241, 0);
    waitForRound(3);
    const float dist3 = walk(1);
    CHECK(dist3 > 2.0f);
    CHECK(acked <= 240);

    // A straggler from the old round arriving mid-round does not derail the server.
    tick(900, 0);
    const float dist3b = walk(241);
    CHECK(dist3b > 2.0f);
    CHECK(acked > 440);
    CHECK(acked <= 480);

    // A client that keeps incrementing across rounds instead of resetting also works.
    const std::uint32_t cont = playAgain(481, 3);
    waitForRound(4);
    const float dist4 = walk(cont);
    CHECK(dist4 > 2.0f);
    CHECK(acked >= cont);

    // "End round" from pause menu (24.11.2026): previously the server booked the round but kept it
    // running; no summary opened for the player, and "Play again" was ignored by the server.
    std::uint32_t seq = cont + 240;
    REQUIRE(phase() != WavePhase::End);
    const int bookedBefore = roundEndedSync;
    PacketLobbyAction pause;
    pause.setPaused = true;
    pause.paused = true;
    client.send(packLobbyAction(pause), true);
    for (int i = 0; i < 10; ++i) tick(seq++, 0);
    PacketLobbyAction endAct;
    endAct.endRound = true;
    client.send(packLobbyAction(endAct), true);
    for (int i = 0; i < 10; ++i) tick(seq++, 0);
    CHECK(phase() == WavePhase::End);       // round is over on the server
    CHECK(snapPhase == WavePhase::End);     // game sees it (opens summary)
    CHECK(roundOverReceived);
    CHECK(roundEndedSync == bookedBefore + 1); // booked exactly once
    CHECK_FALSE(server.game()->stateForPlayer(0).player.dead); // player is alive, as when ending offline
    // After half a second the world stands still: nothing happens behind the summary screen.
    for (int i = 0; i < 60; ++i) tick(seq++, BTN_FORWARD);
    const std::uint32_t stillTick = server.game()->coopTick();
    const Vec3 stillPos = pos();
    for (int i = 0; i < 60; ++i) tick(seq++, BTN_FORWARD);
    CHECK(server.game()->coopTick() == stillTick);
    CHECK(length(pos() - stillPos) < 0.001f);
    CHECK(roundEndedSync == bookedBefore + 1);
    // And "Play again" from this summary starts a new round where the character walks again.
    PacketLobbyAction neu;
    neu.start = true;
    client.send(packLobbyAction(neu), true);
    tick(0, 0);
    for (int i = 0; i < 3; ++i) tick(seq++, 0);
    waitForRound(5);
    CHECK(phase() != WavePhase::End);
    const float dist5 = walk(1);
    CHECK(dist5 > 2.0f);
    CHECK(server.game()->coopTick() > 200);

    client.disconnect();
    for (int i = 0; i < 10; ++i) {
        server.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    api.stop();
    server.stop();
}

TEST_CASE("Co-op late-join (online account API): join mid-combat, hardcore field, anti-exploit, playtime & end lock") {
    TempDir tmp("account_latejoin");
    Values modified = *loadTestValues();
    modified.waves.prepTime = 0.05f; // Wave 1 (combat) starts immediately after 3 ticks
    modified.frag.damage = 100000.0f;
    modified.frag.radius = 1.0f; // Tight radius so hardcore friendly fire does not down the host too
    const auto values = std::make_shared<const Values>(modified);
    auto accounts = std::make_shared<AccountStore>(tmp.path.string(), values, 2000);
    std::string err;
    REQUIRE(accounts->init(&err));

    CoopServer server(values, false, accounts);
    REQUIRE(server.start(0, &err));
    const std::uint16_t udpPort = server.port();
    AccountApiServer api(accounts, &server, values, udpPort);
    REQUIRE(api.start("127.0.0.1", 0, &err));
    const std::uint16_t apiPort = api.port();

    auto registerUser = [&](const std::string& name) {
        const auto res = testHttp(apiPort, "POST", "/api/register",
                                  "{\"name\":\"" + name + "\",\"password\":\"Secret1234!\"}");
        REQUIRE(res.status == 200);
        std::unordered_map<std::string, std::string> f;
        REQUIRE(jsonParseFlat(res.body, f));
        REQUIRE_FALSE(f["token"].empty());
        return f["token"];
    };
    auto getTicket = [&](const std::string& tok, const std::string& body) {
        const auto res = testHttp(apiPort, "POST", "/api/ticket", body, tok);
        REQUIRE(res.status == 200);
        std::unordered_map<std::string, std::string> f;
        REQUIRE(jsonParseFlat(res.body, f));
        REQUIRE_FALSE(f["ticket"].empty());
        return f["ticket"];
    };

    const std::string tokHost = registerUser("HostAlpha");
    const std::string tokLate = registerUser("LateJoiner");
    const std::string tokLate2 = registerUser("LateThird");

    // 1. Host creates public hardcore co-op room and starts the round.
    const std::string ticketHost =
        getTicket(tokHost, "{\"mode\":\"coop_create\",\"private\":\"0\",\"hardcore\":\"1\"}");
    NetClient cHost;
    REQUIRE(cHost.connect("127.0.0.1", udpPort, &err));

    bool hostHello = false, hostWelc = false, hostStartSent = false, hostRound = false;
    std::string roomCode;
    std::uint64_t hostSeed = 0;
    WavePhase hostPhase = WavePhase::Off;
    int hostSeesTeammates = 0;
    bool hostLobbyHasLate = false;

    auto pumpHost = [&]() {
        std::vector<NetClient::Message> msgs;
        cHost.poll(msgs);
        for (const auto& m : msgs) {
            if (m.kind == NetClient::Message::Kind::Connected && !hostHello) {
                PacketHello h;
                h.ticket = ticketHost;
                cHost.send(packHello(h), true);
                hostHello = true;
            } else if (m.kind == NetClient::Message::Kind::Packet) {
                if (m.packetKind == PacketKind::Welcome) {
                    PacketWelcome w;
                    REQUIRE(unpackWelcome(m.data.data(), m.data.size(), w));
                    REQUIRE(w.accepted);
                    roomCode = w.roomCode;
                    hostWelc = true;
                } else if (m.packetKind == PacketKind::LobbyState) {
                    PacketLobbyState lz;
                    if (unpackLobbyState(m.data.data(), m.data.size(), lz)) {
                        for (const auto& sp : lz.players) {
                            if (sp.occupied && sp.name == "LateJoiner") hostLobbyHasLate = true;
                        }
                    }
                } else if (m.packetKind == PacketKind::RoundStart) {
                    PacketRoundStart rs;
                    REQUIRE(unpackRoundStart(m.data.data(), m.data.size(), rs));
                    hostSeed = rs.seed;
                    CHECK(rs.hardcore);
                    hostRound = true;
                } else if (m.packetKind == PacketKind::Snapshot) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(m.data.data(), m.data.size(), sn)) {
                        hostPhase = sn.waves.phase;
                        hostSeesTeammates = static_cast<int>(sn.teammates.size());
                    }
                }
            }
        }
        if (hostWelc && !hostStartSent) {
            PacketLobbyAction a;
            a.start = true;
            cHost.send(packLobbyAction(a), true);
            hostStartSent = true;
        }
    };

    // Let host run until Wave 1 (Combat) is active and ~2 s of playtime have elapsed.
    for (int i = 0; i < 200 && !(hostRound && hostPhase == WavePhase::Combat); ++i) {
        server.step();
        pumpHost();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(hostRound);
    REQUIRE(hostPhase == WavePhase::Combat);
    REQUIRE(hostSeed != 0);
    for (int i = 0; i < 120; ++i) {
        server.step();
        pumpHost();
    }

    // 2. GET /api/rooms shows active room incl. 7th field hardcore=1 (code|host|1|10|1|1|1).
    {
        const auto roomsRes = testHttp(apiPort, "GET", "/api/rooms", {}, tokLate);
        REQUIRE(roomsRes.status == 200);
        std::unordered_map<std::string, std::string> rf;
        REQUIRE(jsonParseFlat(roomsRes.body, rf));
        CHECK(rf["rooms"].find(roomCode + "|HostAlpha|1|10|1|1|1") != std::string::npos);
    }

    // 3. LateJoiner joins mid-Wave 1 (Combat) via room code -> immediately ALIVE + real seed + hardcore + immediate snapshot!
    const std::string ticketLate =
        getTicket(tokLate, "{\"mode\":\"coop_join\",\"code\":\"" + roomCode + "\"}");
    NetClient cLate;
    REQUIRE(cLate.connect("127.0.0.1", udpPort, &err));

    bool lateHello = false, lateWelc = false, lateLobbyBeforeStart = false, lateRound = false, lateSnapReady = false;
    bool lateLobbyHasHost = false;
    PacketRoundStart lateRs;
    PacketSnapshot lateFirstSnap;
    std::vector<PacketKind> lateOrder;

    for (int i = 0; i < 200 && !(lateRound && lateSnapReady && hostSeesTeammates >= 1 && hostLobbyHasLate); ++i) {
        server.step();
        pumpHost();
        std::vector<NetClient::Message> msgs;
        cLate.poll(msgs);
        for (const auto& m : msgs) {
            if (m.kind == NetClient::Message::Kind::Connected && !lateHello) {
                PacketHello h;
                h.ticket = ticketLate;
                cLate.send(packHello(h), true);
                lateHello = true;
            } else if (m.kind == NetClient::Message::Kind::Packet) {
                lateOrder.push_back(m.packetKind);
                if (m.packetKind == PacketKind::Welcome) {
                    PacketWelcome w;
                    REQUIRE(unpackWelcome(m.data.data(), m.data.size(), w));
                    REQUIRE(w.accepted);
                    lateWelc = true;
                } else if (m.packetKind == PacketKind::LobbyState) {
                    PacketLobbyState lz;
                    if (unpackLobbyState(m.data.data(), m.data.size(), lz)) {
                        if (!lateRound) lateLobbyBeforeStart = true;
                        for (const auto& sp : lz.players) {
                            if (sp.occupied && sp.name == "HostAlpha") lateLobbyHasHost = true;
                        }
                    }
                } else if (m.packetKind == PacketKind::RoundStart) {
                    REQUIRE(unpackRoundStart(m.data.data(), m.data.size(), lateRs));
                    lateRound = true;
                } else if (m.packetKind == PacketKind::Snapshot && !lateSnapReady) {
                    REQUIRE(unpackSnapshot(m.data.data(), m.data.size(), lateFirstSnap));
                    lateSnapReady = true;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(lateWelc);
    REQUIRE(lateRound);
    REQUIRE(lateSnapReady);
    CHECK(lateLobbyBeforeStart); // LobbyState arrives BEFORE RoundStart
    CHECK(lateLobbyHasHost);
    CHECK(hostLobbyHasLate);
    CHECK(hostSeesTeammates == 1);
    CHECK(lateRs.seed == hostSeed);
    CHECK(lateRs.hardcore);
    CHECK(lateFirstSnap.waves.phase == WavePhase::Combat);
    CHECK(lateFirstSnap.waves.wave == 1);
    CHECK_FALSE(lateFirstSnap.player.bledOut);
    CHECK_FALSE(lateFirstSnap.player.dead);
    CHECK(lateFirstSnap.player.health > 0.0f);
    REQUIRE(lateFirstSnap.teammates.size() == 1);
    CHECK(lateFirstSnap.teammates[0].name == "HostAlpha");

    // 4. Anti-exploit: LateJoiner cooks grenade until downed, disconnects, and rejoins the same wave -> spectator!
    std::uint32_t lateSeq = 1;
    bool lateDowned = false;
    for (int i = 0; i < 300 && !lateDowned; ++i) {
        PacketClientInput ce;
        ce.seq = lateSeq++;
        ce.input.buttons = BTN_GRENADE;
        cLate.send(packClientInput(ce), false);
        server.step();
        pumpHost();
        std::vector<NetClient::Message> msgs;
        cLate.poll(msgs);
        for (const auto& m : msgs) {
            if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Snapshot) {
                PacketSnapshot sn;
                if (unpackSnapshot(m.data.data(), m.data.size(), sn) &&
                    (sn.player.downed || sn.player.bledOut)) {
                    lateDowned = true;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(lateDowned);
    cLate.disconnect();
    for (int i = 0; i < 20; ++i) {
        server.step();
        pumpHost();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(hostPhase == WavePhase::Combat);

    // Check playtime delta: LateJoiner has significantly less playtime booked than total round time.
    {
        AccountProfile pLate;
        REQUIRE(accounts->loadProfile("latejoiner", &pLate));
        CHECK(pLate.progress.stats.playtime < server.game()->state().waves.time - 1.0f);
    }

    // Rejoin by LateJoiner in the same wave -> must enter as spectator!
    const std::string ticketLateRejoin =
        getTicket(tokLate, "{\"mode\":\"coop_join\",\"code\":\"" + roomCode + "\"}");
    NetClient cLateRejoin;
    REQUIRE(cLateRejoin.connect("127.0.0.1", udpPort, &err));
    bool rejoinHello = false, rejoinSnapReady = false;
    PacketSnapshot rejoinSnap;
    for (int i = 0; i < 200 && !rejoinSnapReady; ++i) {
        server.step();
        pumpHost();
        std::vector<NetClient::Message> msgs;
        cLateRejoin.poll(msgs);
        for (const auto& m : msgs) {
            if (m.kind == NetClient::Message::Kind::Connected && !rejoinHello) {
                PacketHello h;
                h.ticket = ticketLateRejoin;
                cLateRejoin.send(packHello(h), true);
                rejoinHello = true;
            } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Snapshot) {
                if (unpackSnapshot(m.data.data(), m.data.size(), rejoinSnap)) rejoinSnapReady = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(rejoinSnapReady);
    CHECK(rejoinSnap.player.bledOut); // Anti-exploit kicks in!

    // 5. End round (host goes down with grenade -> all defeated -> WavePhase::End):
    //    room disappears from /api/rooms and joining by code is cleanly rejected!
    std::uint32_t hostSeq = 1;
    for (int i = 0; i < 360 && hostPhase != WavePhase::End; ++i) {
        PacketClientInput ce;
        ce.seq = hostSeq++;
        ce.input.buttons = BTN_GRENADE;
        cHost.send(packClientInput(ce), false);
        server.step();
        pumpHost();
        std::vector<NetClient::Message> dummy;
        cLateRejoin.poll(dummy);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(hostPhase == WavePhase::End);
    // 2 more ticks so room list update is guaranteed to have run.
    server.step();
    server.step();

    {
        const auto roomsEnd = testHttp(apiPort, "GET", "/api/rooms", {}, tokLate2);
        REQUIRE(roomsEnd.status == 200);
        CHECK(roomsEnd.body.find(roomCode) == std::string::npos);
    }
    {
        const std::string ticketEnd =
            getTicket(tokLate2, "{\"mode\":\"coop_join\",\"code\":\"" + roomCode + "\"}");
        NetClient cEnd;
        REQUIRE(cEnd.connect("127.0.0.1", udpPort, &err));
        bool endHello = false, endRejected = false;
        std::string reason;
        for (int i = 0; i < 200 && !endRejected; ++i) {
            server.step();
            pumpHost();
            std::vector<NetClient::Message> msgs;
            cEnd.poll(msgs);
            for (const auto& m : msgs) {
                if (m.kind == NetClient::Message::Kind::Connected && !endHello) {
                    PacketHello h;
                    h.ticket = ticketEnd;
                    cEnd.send(packHello(h), true);
                    endHello = true;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome) {
                    PacketWelcome w;
                    if (unpackWelcome(m.data.data(), m.data.size(), w) && !w.accepted) {
                        endRejected = true;
                        reason = w.reason;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(endRejected);
        CHECK_FALSE(reason.empty());
        cEnd.disconnect();
    }

    cLateRejoin.disconnect();
    cHost.disconnect();
    for (int i = 0; i < 10; ++i) {
        server.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    api.stop();
    server.stop();
}

TEST_CASE("Account API: returns protocol and update revision in /api/health, /api/profile, /api/rooms, and /api/ticket") {
    TempDir tmp("account_update_meta");
    auto values = loadTestValues();
    auto accounts = std::make_shared<AccountStore>((tmp.path / "data").string(), values, 2000);
    std::string err;
    REQUIRE(accounts->init(&err));

    // Create small local update package (without real crypto signature - UpdateSource only checks 64 bytes + file hashes).
    const std::filesystem::path updDir = tmp.path / "update_pkg";
    std::filesystem::create_directories(updDir / "paket");
    {
        std::ofstream out(updDir / "Milly.exe", std::ios::binary | std::ios::trunc);
        out << "TEST_BINARY";
    }
    UpdateManifest manifest;
    REQUIRE_MESSAGE(buildManifest(updDir.string(), 202611291234ULL, "29.11.2026 12:34", manifest, &err), err);
    const std::string manifestText = writeManifest(manifest);
    REQUIRE(writeFileBytes((updDir / "paket" / "manifest.txt").string(), manifestText.data(), manifestText.size()));
    const std::vector<std::uint8_t> dummySig(SIGNATURE_BYTES, 0xABu);
    REQUIRE(writeFileBytes((updDir / "paket" / "manifest.sig").string(), dummySig.data(), dummySig.size()));

    CoopServer server(values, false, accounts);
    REQUIRE(server.start(0, &err));
    REQUIRE_MESSAGE(server.loadUpdateSource(updDir.string(), &err), err);

    AccountApiServer api(accounts, &server, values, server.port());
    REQUIRE(api.start("127.0.0.1", 0, &err));
    const std::uint16_t apiPort = api.port();

    auto checkMeta = [](const std::string& body) {
        std::unordered_map<std::string, std::string> fields;
        REQUIRE(jsonParseFlat(body, fields));
        CHECK(fields["ok"] == "true");
        CHECK(fields["protocol"] == std::to_string(NET_PROTOCOL_VERSION));
        CHECK(fields["update_build"] == "202611291234");
        CHECK(fields["update_version"] == "29.11.2026 12:34");
    };

    const auto health = testHttp(apiPort, "GET", "/api/health");
    REQUIRE(health.status == 200);
    checkMeta(health.body);

    const auto reg = testHttp(apiPort, "POST", "/api/register", "{\"name\":\"UpdTester\",\"password\":\"Secret1234!\"}");
    REQUIRE(reg.status == 200);
    std::unordered_map<std::string, std::string> regFields;
    REQUIRE(jsonParseFlat(reg.body, regFields));
    const std::string tok = regFields["token"];
    REQUIRE_FALSE(tok.empty());

    const auto profile = testHttp(apiPort, "GET", "/api/profile", {}, tok);
    REQUIRE(profile.status == 200);
    checkMeta(profile.body);

    const auto rooms = testHttp(apiPort, "GET", "/api/rooms", {}, tok);
    REQUIRE(rooms.status == 200);
    checkMeta(rooms.body);

    const auto ticket = testHttp(apiPort, "POST", "/api/ticket", "{\"mode\":\"solo\"}", tok);
    REQUIRE(ticket.status == 200);
    checkMeta(ticket.body);

    api.stop();
    server.stop();
}

TEST_CASE("Account API: stop() cancels slow HTTP connections and joins all workers before destruction") {
    TempDir tmp("account_shutdown_slow");
    auto values = loadTestValues();
    auto accounts = std::make_shared<AccountStore>((tmp.path / "data").string(), values, 2000);
    std::string err;
    REQUIRE(accounts->init(&err));

    auto api = std::make_unique<AccountApiServer>(accounts, nullptr, values, 27015);
    REQUIRE(api->start("127.0.0.1", 0, &err));
    const std::uint16_t apiPort = api->port();

    REQUIRE(netInit());
#ifdef _WIN32
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s != INVALID_SOCKET);
#else
    int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s >= 0);
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(apiPort);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    REQUIRE(::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);

    // Send only a partial HTTP request so the worker stays blocked waiting for the rest of the header.
    const std::string partial = "GET /api/health HTTP/1.1\r\nHost: 127.0.0.1\r\n";
    REQUIRE(::send(s, partial.data(), static_cast<int>(partial.size()), 0) == static_cast<int>(partial.size()));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // Destroy the API server while the slow connection is still open: must stop quickly and join the worker.
    const auto t0 = std::chrono::steady_clock::now();
    api->stop();
    api.reset();
    const auto elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(elapsedMs < 2000);

    // Completing the request after destruction must NOT yield an HTTP 200 OK response (nor UAF under ASan).
    const std::string tail = "\r\n";
#ifdef MSG_NOSIGNAL
    constexpr int sendFlags = MSG_NOSIGNAL;
#else
    constexpr int sendFlags = 0;
#endif
    (void)::send(s, tail.data(), static_cast<int>(tail.size()), sendFlags);
    std::string reply;
    char buf[512];
    for (;;) {
        const int n = static_cast<int>(::recv(s, buf, sizeof buf, 0));
        if (n <= 0) break;
        reply.append(buf, static_cast<std::size_t>(n));
    }
    CHECK(reply.find("200 OK") == std::string::npos);

#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
    netShutdown();
}

TEST_CASE("Account API: PUT /api/builds rejects stale out-of-order revisions without overwriting newer loadouts") {
    TempDir tmp("account_builds_rev");
    auto values = loadTestValues();
    auto accounts = std::make_shared<AccountStore>((tmp.path / "data").string(), values, 2000);
    std::string err;
    REQUIRE(accounts->init(&err));

    AccountApiServer api(accounts, nullptr, values, 27015);
    REQUIRE(api.start("127.0.0.1", 0, &err));
    const std::uint16_t apiPort = api.port();

    const auto reg = testHttp(apiPort, "POST", "/api/register", "{\"name\":\"RevTester\",\"password\":\"Secret1234!\"}");
    REQUIRE(reg.status == 200);
    std::unordered_map<std::string, std::string> regFields;
    REQUIRE(jsonParseFlat(reg.body, regFields));
    const std::string tok = regFields["token"];
    REQUIRE_FALSE(tok.empty());

    BuildStore slot0;
    slot0.activeSlot = 0;
    slot0.occupied[0] = true;
    slot0.slots[0] = slot0.current;

    BuildStore slot1 = slot0;
    slot1.activeSlot = 1;
    slot1.occupied[1] = true;
    slot1.slots[1] = slot1.current;

    // Newer revision (2, slot 1) arrives first and is persisted.
    const std::string bodyRev2 = "{\"builds\":\"" + jsonEscape(toText(slot1)) +
                                 "\",\"revision\":2,\"client_id\":\"clientA\"}";
    const auto r2 = testHttp(apiPort, "PUT", "/api/builds", bodyRev2, tok);
    REQUIRE(r2.status == 200);

    // Delayed older revision (1, slot 0) from the same client arrives later -> rejected with 409.
    const std::string bodyRev1 = "{\"builds\":\"" + jsonEscape(toText(slot0)) +
                                 "\",\"revision\":1,\"client_id\":\"clientA\"}";
    const auto r1 = testHttp(apiPort, "PUT", "/api/builds", bodyRev1, tok);
    CHECK(r1.status == 409);

    // Stored profile on disk must still have slot 1!
    {
        const auto prof = testHttp(apiPort, "GET", "/api/profile", {}, tok);
        REQUIRE(prof.status == 200);
        std::unordered_map<std::string, std::string> pf;
        REQUIRE(jsonParseFlat(prof.body, pf));
        const BuildStore stored = buildStoreFromText(pf["builds"], *values);
        CHECK(stored.activeSlot == 1);
    }

    // A restarted client (fresh client_id) starting at revision 1 is still accepted.
    const std::string bodyRestart = "{\"builds\":\"" + jsonEscape(toText(slot0)) +
                                    "\",\"revision\":1,\"client_id\":\"clientB\"}";
    const auto rRestart = testHttp(apiPort, "PUT", "/api/builds", bodyRestart, tok);
    CHECK(rRestart.status == 200);

    // Legacy client without revision field remains backward-compatible.
    const std::string bodyLegacy = "{\"builds\":\"" + jsonEscape(toText(slot1)) + "\"}";
    const auto rLegacy = testHttp(apiPort, "PUT", "/api/builds", bodyLegacy, tok);
    CHECK(rLegacy.status == 200);

    api.stop();
}

TEST_CASE("AccountStore: migrates old trigger=full_auto_conversion and drops fire_mode_conversion on profile load") {
    const auto values = loadTestValues();
    TempDir dir("acct_migrate");
    AccountStore store(dir.path.string(), values, 1000);
    std::string err;
    REQUIRE_MESSAGE(store.init(&err), err);
    store.setRateLimit(false);

    std::string tok, name;
    REQUIRE(store.registerAccount("Migrator", "secretpass1", "127.0.0.1", &tok, &name, &err));

    // Give the account enough weapon XP on Glock 17 & SKS so full_auto_conversion is unlocked.
    Progress prog;
    prog.playerXp = 500000;
    for (int k = 0; k < WEAPON_COUNT; ++k) prog.weapons[static_cast<std::size_t>(k)].xp = 500000;
    const std::string legacyBuilds =
        "current = \"primary=dmr;secondary=pistol;dmr:trigger=full_auto_conversion;"
        "pistol:trigger=full_auto_conversion;assault_rifle:trigger=fire_mode_conversion\"\n"
        "slot_1 = \"primary=assault_rifle;secondary=pistol;"
        "pistol:trigger=full_auto_conversion,conversion=carbine_kit\"\n";
    REQUIRE_MESSAGE(store.importState("Migrator", toText(prog), legacyBuilds, &err), err);

    AccountProfile loaded;
    REQUIRE_MESSAGE(store.loadProfile("migrator", &loaded, &err), err);
    CHECK(loaded.builds.current.buildOf(WeaponClass::Pistol).in(Slot::Trigger).empty());
    CHECK(loaded.builds.current.buildOf(WeaponClass::Pistol).in(Slot::ConversionKit) == "carbine_kit");
    CHECK(loaded.builds.current.buildOf(WeaponClass::Dmr).in(Slot::Trigger).empty());
    CHECK(loaded.builds.current.buildOf(WeaponClass::Dmr).in(Slot::ConversionKit) == "full_auto_conversion");
    CHECK(loaded.builds.current.buildOf(WeaponClass::AssaultRifle).in(Slot::Trigger).empty());
    CHECK(loaded.builds.slots[0].buildOf(WeaponClass::Pistol).in(Slot::Trigger).empty());
    CHECK(loaded.builds.slots[0].buildOf(WeaponClass::Pistol).in(Slot::ConversionKit) == "carbine_kit");
}
