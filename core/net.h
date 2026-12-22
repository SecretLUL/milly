// Network protocol & ENet layer for co-op multiplayer (M6).
// Runs headless on Windows and Linux (milly_server and milly).
#pragma once

#include "core/build.h"
#include "core/input.h"
#include "core/event.h"
#include "core/game_state.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace milly {

// v3 (M5d, step 14): lobby sends each player's full loadout (3D lobby), and server
// answers a status query without assigning a slot.
// v4 (M5d, step 16): counters in snapshot, perk slots.
// v5 (M6): accounts/one-time ticket, multiple parallel solo/co-op rooms, online solo pause, authoritative progress sync.
// v6: M249 (LMG), M32 GL (grenade launcher), Perk "Weapon Master" (3rd weapon slot), 7 weapon counters in snapshot.
// v7: SKS (DMR), AS VAL (suppressed assault rifle), 9 weapon counters in snapshot.
// v8: 6 new weapons (15 weapon counters in snapshot), ShieldBearer (4-bit EnemyType + viewport/shield status in 23-byte enemy block),
//     wave risk, co-op revive protection, assists/savior & award counters (compact teammate packing).
// v9: Mega-Update: RPG-7 (16 weapons), lethal/tactical/field equipment, special waves, mini-objectives (HVT/supply),
//     rare loot & loan weapons, killstreaks (UAV/Mortar/Overdrive), ping system, downed pistol, Hardcore mode,
//     PlayerState quantization saves 37 B for MTU < 1350 B.
// v10: Equipped knife (slot 4 / flag bit & stab type), loan weapon sync (slot+seed for player & teammates),
//      recoil sync (yaw/pitch), dedicated overdrive timer, sub-tick lag compensation (targetTickFrac).
// v11: Commander VEX (compact VexState, boss blackout remaining, 2-wave buffs with zero cost when inactive).
// v12: Co-op up to 10 players (MAX_COOP_PLAYERS = 10), 16-bit masks (riskVotesMask, usedMask),
//      4-bit sentry target indices, up to 10 pings / 24 world objects, compact teammate packing (pos16/varint), 160 ENet peers.
// v13: Mini-boss HP & maxHealth in 1-HP u16 (Juggernaut/Pyromaniac/Phantom/Technician up to 65535 HP, +2 B only for mini-bosses),
//      VEX shield & shieldMax in 1-HP u16 (up to 65535 HP for 10-player co-op without 6500 cap).
// v14 (Skeleton 29.11.2026): 3 new field equipment & 5 new killstreaks: fieldType 3 bits (flags3), killstreak counter
//      as varint (> 255), one conditional block per feature group in own player (0 extra bytes when inactive),
//      2 bits per group in teammate (+1 B), world block in dedicated packet FieldKsWorld (only when non-empty; snapshot bit 5
//      of phase indicates presence).
// v15 (Player profile, 30.11.2026): player appearance (skin, accessories, avatar, banner, level; 7 bytes as
//      fixed numbers) in Hello and per player in LobbyState (instead of reserved byte), new packet AppearanceUpdate.
//      Snapshot remains unchanged: teammate appearance in-round comes from the last LobbyState.
// v16 (30.11.2026): 33 medals (instead of 10), compactly encoded in snapshot (only entries > 0 as u8-ID + u16-count).
// v17 (02.12.2026): 1v1 PvP Duel mode (Killhouse): room mode & mirror toggle in Hello/Welcome/Lobby/RoundStart,
//      rematch vote in LobbyAction/LobbyState, compact PvpState block in Snapshot (bit 6 of phase; 0 extra bytes in PvE),
//      KillFeed victimName and ProgressEvent pvp flag.
// v18 (04.12.2026): v3.0 Post-Wave-10 Overdrive & Chaos Update foundation: conditional OverdriveWorld packet
//      (bit 7 of snapshot phase; 0 extra bytes when Overdrive is inactive), 1-bit mini scale flag in enemy block.
// v19 (05.12.2026): Juggernaut helmetHpFraction (1 B in mini-boss enemy block) and Crossbow GRENADE_BOLT variant byte
//      (boltEffect + helmetPenetration flag in snapshot grenade block).
// v20 (06.12.2026): Napalm Tactical Map Tablet: conditional 6-byte strike order (x*16, z*16, angle16) in
//      PacketClientInput (using unused upper bits of nHist header; 0 extra bytes on normal ticks).
// v21 (06.12.2026): FN SCAR-H (18th weapon, WEAPON_COUNT = 18).
// v22 (06.12.2026): K9 Dogs (EnemyType::K9, ENEMY_TYPE_COUNT = 14) & K9 Unit killstreak (KillstreakKind::K9Unit,
//      KILLSTREAK_COUNT = 9, Friendly K9 pack in PacketFieldKsWorld bit 4).
// v23 (07.12.2026): Teammate reload sync (bit 4 of teammate slot byte + conditional 1-byte reloadRatio when reloading;
//      0 extra bytes when idle).
// v24 (07.12.2026): Akimbo dual-wielding sync:
//      - Own/spectator WeaponState: reloading byte carries akimbo flag (bit 1) + akimboReloadMask (bits 2..3);
//        conditional ammoLeft (i16) + muzzleFlashLeft (u8) + shotNumberLeft (uvar) ONLY when akimbo == true
//        (0 extra bytes for all non-Akimbo weapons).
//      - Teammates / 1v1 PvP opponent: slot byte bit 5 flags akimbo; when akimbo == true (no ADS), the low 4 bits
//        of the ads/flash byte carry muzzleFlashLeft (0 extra bytes for both non-Akimbo and Akimbo).
// v25 (07.12.2026): Browning 725 shotgun & Kar98k bolt-action rifle (WEAPON_COUNT = 20).
// v26 (08.12.2026): Mk 14 EBR, FN FAL, Barrett M82A1, PKP Pecheneg & MG4 (WEAPON_COUNT = 25).
// v27 (08.12.2026): Milly v4.0 "Operation Fortress":
//      - Conditional 3-byte Fortress command in PacketClientInput (bit 6 of header; 0 extra bytes on normal ticks).
//      - Own-player FortressPlayerState in writePlayerCompact (flags3 bit 7; 0 extra bytes in PvP/Range).
//      - PacketKind::BaseWorld (19) for 4 sectors, breakReadyMask & 23 build pads (ris2 bit 15; <= 271 B worst case).
//      - PacketKind::EnemyBatch (22) + pos16 enemy positions (6 B) + SNAPSHOT_INLINE_ENEMY_CAP = 20 so 10-player co-op
//        with 56 simultaneous enemies + VEX stays strictly under 1,350 B MTU.
// v28 (22.12.2026): M1911A1 (WEAPON_COUNT = 26).
inline constexpr std::uint32_t NET_PROTOCOL_VERSION = 28;
inline constexpr std::uint16_t NET_DEFAULT_PORT = 27015;
inline constexpr int NET_CHANNEL_RELIABLE = 0;
inline constexpr int NET_CHANNEL_FAST = 1;
inline constexpr int NET_CHANNEL_COUNT = 2;

// Single-UDP-packet payload budget for unreliable ENet packets (Snapshots, FieldKsWorld, ClientInput).
// Staying strictly under 1,350 bytes avoids IP/UDP fragmentation across typical 1,400..1,500 B internet MTUs.
inline constexpr std::size_t NET_MTU_BUDGET_BYTES = 1350;
// Maximum enemies serialized inline inside PacketSnapshot; overflow enemies [20..55] travel in PacketEnemyBatch.
inline constexpr std::size_t SNAPSHOT_INLINE_ENEMY_CAP = 20;
// Exact / upper-bound wire sizes for fixed-layout packets (verified against pack*() in tests/test_net_mtu.cpp).
inline constexpr std::size_t NET_WIRE_STATUS_REQUEST_BYTES = 1;
inline constexpr std::size_t NET_WIRE_STATUS_RESPONSE_BYTES = 13;
inline constexpr std::size_t NET_WIRE_ROUND_START_BYTES = 16;
inline constexpr std::size_t NET_WIRE_LOBBY_ACTION_BYTES = 14;
inline constexpr std::size_t NET_WIRE_APPEARANCE_UPDATE_BYTES = 8;
inline constexpr std::size_t NET_WIRE_CLIENT_INPUT_MAX_BYTES = 124;

static_assert(NET_WIRE_STATUS_REQUEST_BYTES < NET_MTU_BUDGET_BYTES, "StatusRequest exceeds ENet MTU budget");
static_assert(NET_WIRE_STATUS_RESPONSE_BYTES < NET_MTU_BUDGET_BYTES, "StatusResponse exceeds ENet MTU budget");
static_assert(NET_WIRE_ROUND_START_BYTES < NET_MTU_BUDGET_BYTES, "RoundStart exceeds ENet MTU budget");
static_assert(NET_WIRE_LOBBY_ACTION_BYTES < NET_MTU_BUDGET_BYTES, "LobbyAction exceeds ENet MTU budget");
static_assert(NET_WIRE_APPEARANCE_UPDATE_BYTES < NET_MTU_BUDGET_BYTES, "AppearanceUpdate exceeds ENet MTU budget");
static_assert(NET_WIRE_CLIENT_INPUT_MAX_BYTES < NET_MTU_BUDGET_BYTES, "ClientInput exceeds ENet MTU budget");

enum class PacketKind : std::uint8_t {
    Hello = 1,
    LoadoutUpdate = 2,
    LobbyAction = 3,
    ClientInput = 4,
    StatusRequest = 5,    // "Who's there?" without joining (M5d): server replies with StatusResponse
    AppearanceUpdate = 6, // v15: new appearance (skin, accessories, avatar, banner); server validates & broadcasts

    Welcome = 10,
    LobbyState = 11,
    RoundStart = 12,
    Snapshot = 13,
    EventPacket = 14,
    StatusResponse = 15,
    ProgressSync = 16, // M6: authoritative server save state + messages to player
    FieldKsWorld = 17, // v14: stations, napalm, player sentries, drones ... (unreliable, only when non-empty)
    OverdriveWorld = 18, // v18: v3.0 Overdrive & Chaos shared + per-player state (only when active)
    BaseWorld = 19,      // v27: Operation Fortress sectors, break-ready mask & 23 build pads (only when non-empty)

    // Self-updater (M5d, step 17): own fixed format, independent of NET_PROTOCOL_VERSION
    // (core/update.h). These four numbers must never change, otherwise old builds cannot find updates.
    UpdateInfoRequest = 20,
    UpdateChunkRequest = 21,
    EnemyBatch = 22,     // v27: overflow enemies beyond SNAPSHOT_INLINE_ENEMY_CAP (keeps 10p+56 enemies < 1350 B MTU)
    UpdateInfo = 30,
    UpdateChunk = 31,
};

struct PacketHello {
    std::uint32_t version = NET_PROTOCOL_VERSION;
    std::string name;
    std::string loadoutText;
    std::string ticket; // M6: 64-hex one-time ticket from HTTPS API (empty for local server without accounts)
    // v15: desired appearance (server validates against save state when accounts are enabled). If omitted
    // (hasAppearance == false), server uses saved appearance with accounts, otherwise default.
    bool hasAppearance = false;
    NetAppearance appearance;
    bool wantPvp1v1 = false;   // v17: self-hosted (no ticket) join/create 1v1 PvP room
    bool wantFortress = false; // v27: self-hosted (no ticket) join/create Operation Fortress room
};

struct PacketLobbyAction {
    bool ready = false;
    bool start = false;
    bool backToLobby = false;
    bool setPaused = false;    // M6: pause / resume round in online solo room
    bool paused = false;
    bool endRound = false;     // M6: "End round" -> server books & saves immediately
    bool setHardcore = false;  // v9: toggle Hardcore mode in lobby (host / slot 0)
    bool hardcore = false;
    bool setMirrorRandom = false; // v17: toggle Mirror Random Weapon in 1v1 lobby (host / slot 0)
    bool mirrorRandom = false;
    bool rematchVote = false;     // v17: vote for instant rematch at 1v1 match end
    bool setFortress = false;     // v27: toggle Operation Fortress mode in PvE lobby (host / slot 0)
    bool fortress = false;
};

struct ClientInputEntry {
    std::uint32_t seq = 0;
    std::uint32_t targetTick = 0; // observed server tick (lag compensation)
    Input input;
    std::uint8_t targetTickFrac = 0; // v10: sub-tick fraction (0..255) between targetTick and targetTick+1
};

struct PacketClientInput {
    std::uint32_t seq = 0;
    std::uint32_t targetTick = 0; // last observed server tick (lag compensation)
    std::uint8_t targetTickFrac = 0; // v10: sub-tick fraction (0..255) between targetTick and targetTick+1
    Input input;
    // Up to 3 older inputs for redundancy against UDP packet loss (0% lost shots).
    std::vector<ClientInputEntry> history;
    // Optional spectator target (teammate slot 0..9; -1 = not spectating).
    std::int8_t spectatorSlot = -1;
};

struct PacketWelcome {
    bool accepted = false;
    std::int8_t ownSlot = -1;
    bool openMode = false;
    bool isSolo = false;
    bool withAccount = false;
    bool roomPrivate = false;
    std::string roomCode;
    std::string reason;
    bool isPvp1v1 = false;     // v17: 1v1 PvP room
    bool mirrorRandom = false; // v17: Mirror Random Weapon enabled
    bool fortress = false;     // v27: Operation Fortress room
};

struct LobbyPlayerInfo {
    bool occupied = false;
    std::string name;
    std::uint8_t primaryWeapon = 0;
    bool ready = false;
    std::uint16_t pingMs = 0;
    std::string loadoutText; // full loadout (for figures in the 3D lobby, M5d)
    NetAppearance appearance; // v15: skin, accessories, avatar, banner, and level (validated by server)
};

// Response to status request: current server state.
struct PacketStatusResponse {
    std::uint32_t version = NET_PROTOCOL_VERSION;
    std::uint8_t players = 0;
    std::uint8_t maxPlayers = MAX_COOP_PLAYERS;
    bool inGame = false;
    bool openMode = false;
    std::uint16_t wave = 0;
    bool accountRequired = false;
    std::uint8_t activeRooms = 0;
};

struct PacketLobbyState {
    bool inGame = false;
    bool openMode = false;
    bool roomPrivate = false;
    bool hardcore = false; // v9: lobby Hardcore mode
    std::string roomCode;
    std::array<LobbyPlayerInfo, MAX_COOP_PLAYERS> players{};
    bool isPvp1v1 = false;             // v17: 1v1 PvP room
    bool mirrorRandom = false;         // v17: Mirror Random Weapon toggle
    std::uint8_t rematchVotesMask = 0; // v17: bit i = slot i voted for rematch
    bool fortress = false;             // v27: Operation Fortress mode
};

struct PacketRoundStart {
    std::uint64_t seed = 1;
    bool openMode = false;
    std::int8_t ownSlot = 0;
    bool isSolo = false;
    bool hardcore = false;     // v9: Hardcore mode of the started round
    bool isPvp1v1 = false;     // v17: 1v1 PvP duel on Killhouse
    bool mirrorRandom = false; // v17: Mirror Random Weapon active
    bool fortress = false;     // v27: Operation Fortress mode active
};

// M6: Authoritative save state & notifications from server (read-only on client).
struct PacketProgressSync {
    std::string progressText;
    std::vector<std::string> messages;
    bool roundEnded = false;
};

struct PacketSnapshot {
    std::uint32_t serverTick = 0;
    std::uint32_t ackedSeq = 0;
    WaveState waves;
    PlayerState player;
    // Only weaponSlots travel in the packet. `weapon` (in hand) and `stowedWeapon` (stowed) are populated
    // by unpackSnapshot: slot `activeWeapon` and the slot after it. What the sender puts here is ignored.
    WeaponState weapon;
    WeaponState stowedWeapon;
    std::array<WeaponState, STATE_WEAPON_SLOTS> weaponSlots{};
    int weaponCount = 2;
    int activeWeapon = 0;
    int kills = 0, headshots = 0, xpTotal = 0, streak = 0, bestStreak = 0;
    std::array<int, MEDAL_COUNT> medals{};
    // M5d, step 16 (Protocol v4): counters for summary and stats
    float longestHit = 0.0f, damage = 0.0f;
    int revives = 0; // how many times this player revived a teammate
    // --- co-op waves (Protocol v8): teamplay & end-of-round awards ---
    int assists = 0, saviorKills = 0, explosionKills = 0, specialistKills = 0, damageTaken = 0;
    std::array<WeaponCounter, WEAPON_COUNT> weaponCounters{};
    float flashbang = 0.0f, earRinging = 0.0f;
    std::vector<TeammateState> teammates;
    // Living enemies with their fixed slot in GameState::soldiers.
    struct EnemyEntry {
        std::uint16_t index = 0;
        SoldierState state;
    };
    std::vector<EnemyEntry> enemies;
    std::vector<Grenade> grenades;
    std::vector<SmokeCloud> smoke;
    std::uint32_t barrelsStandingMask = 0; // bit i = barrel i is standing
    std::vector<LootDrop> loot;
    std::vector<FlyingHelmet> helmets;
    // --- Mega-Update (v9) ---
    std::vector<FireField> firePatches;
    std::vector<WorldObject> worldObjects;
    std::vector<WorldPing> pings;
    std::vector<MortarTarget> mortarTargets;
    std::vector<SentryState> sentries; // Phase 1 Boss: active Sentry Guns (only when !empty)
    VexState vex;                      // Phase 2 BIG BOSS: Commander VEX (only when vex.active)
    SpectatorState spectator;          // only set when receiver is bled out and spectating
    bool hasFieldKs = false;           // v14: a FieldKsWorld block is active (arrives in FieldKsWorld packet)
    PvpState pvp;                      // v17: 1v1 PvP state (0 extra bytes in PvE when !pvp.active)
    bool hasOverdrive = false;         // v18: Overdrive is active (arrives in OverdriveWorld packet)
    bool hasBaseWorld = false;         // v27: Operation Fortress world state arrives in BaseWorld packet (ris2 bit 15)
    bool hasEnemyBatch = false;        // v27: overflow enemies arrive in EnemyBatch packet (nEn bit 15)
};

// v27: Operation Fortress shared world state (sectors, break-ready mask & active/rebuilding build pads).
struct PacketBaseWorld {
    std::uint32_t serverTick = 0;
    FortressWorldState world;
};

// v27: Overflow enemies [SNAPSHOT_INLINE_ENEMY_CAP..55] packed once per room so 10p Snapshot stays < 1,350 B MTU.
struct PacketEnemyBatch {
    std::uint32_t serverTick = 0;
    std::vector<PacketSnapshot::EnemyEntry> enemies;
};

// v14 (Skeleton 29.11.2026): world-wide state of new field equipment & killstreaks. Dedicated packet so
// Snapshot stays under the 1,350 B MTU; one conditional block per group (packed in core/game_field_new.cpp, game_ks_*.cpp).
struct PacketFieldKsWorld {
    std::uint32_t serverTick = 0;
    FieldKsWorld world;
};

// v18: Overdrive & Chaos shared world state + receiving player's Overdrive state. Dedicated conditional packet
// so regular PvE/PvP snapshots stay well under the 1,350 B MTU.
struct PacketOverdriveWorld {
    std::uint32_t serverTick = 0;
    OverdriveWorldState world;
    OverdrivePlayerState player;
};

struct PacketEvents {
    std::uint32_t serverTick = 0;
    std::vector<Event> events;
    std::vector<Tracer> tracers;
    std::vector<KillFeedEntry> killFeed;
    std::vector<XpPopup> xp;
    std::vector<AwardPopup> awards;
    std::vector<DamageIndicator> damage;
    std::vector<DamageIndicator> detected;
    std::vector<ProgressEvent> progress;
    bool hitMarker = false, hitKill = false, hitHead = false, hitArmor = false;
    float damageFlash = 0.0f;
};

// Serialization (with length and bounds checking).
std::vector<std::uint8_t> packHello(const PacketHello& p);
bool unpackHello(const std::uint8_t* data, std::size_t size, PacketHello& p);

std::vector<std::uint8_t> packLoadoutUpdate(const std::string& loadoutText);
bool unpackLoadoutUpdate(const std::uint8_t* data, std::size_t size, std::string& loadoutText);

std::vector<std::uint8_t> packAppearanceUpdate(const NetAppearance& appearance);
bool unpackAppearanceUpdate(const std::uint8_t* data, std::size_t size, NetAppearance& appearance);

std::vector<std::uint8_t> packLobbyAction(const PacketLobbyAction& p);
bool unpackLobbyAction(const std::uint8_t* data, std::size_t size, PacketLobbyAction& p);

std::vector<std::uint8_t> packClientInput(const PacketClientInput& p);
bool unpackClientInput(const std::uint8_t* data, std::size_t size, PacketClientInput& p);

std::vector<std::uint8_t> packWelcome(const PacketWelcome& p);
bool unpackWelcome(const std::uint8_t* data, std::size_t size, PacketWelcome& p);

std::vector<std::uint8_t> packLobbyState(const PacketLobbyState& p);
bool unpackLobbyState(const std::uint8_t* data, std::size_t size, PacketLobbyState& p);

std::vector<std::uint8_t> packStatusRequest();
bool unpackStatusRequest(const std::uint8_t* data, std::size_t size);
std::vector<std::uint8_t> packStatusResponse(const PacketStatusResponse& p);
bool unpackStatusResponse(const std::uint8_t* data, std::size_t size, PacketStatusResponse& p);

std::vector<std::uint8_t> packRoundStart(const PacketRoundStart& p);
bool unpackRoundStart(const std::uint8_t* data, std::size_t size, PacketRoundStart& p);

std::vector<std::uint8_t> packSnapshot(const PacketSnapshot& p);
bool unpackSnapshot(const std::uint8_t* data, std::size_t size, PacketSnapshot& p);

std::vector<std::uint8_t> packFieldKsWorld(const PacketFieldKsWorld& p);
bool unpackFieldKsWorld(const std::uint8_t* data, std::size_t size, PacketFieldKsWorld& p);
std::vector<std::uint8_t> packOverdriveWorld(const PacketOverdriveWorld& p);
bool unpackOverdriveWorld(const std::uint8_t* data, std::size_t size, PacketOverdriveWorld& p);
std::vector<std::uint8_t> packBaseWorld(const PacketBaseWorld& p);
bool unpackBaseWorld(const std::uint8_t* data, std::size_t size, PacketBaseWorld& p);
std::vector<std::uint8_t> packEnemyBatch(const PacketEnemyBatch& p);
bool unpackEnemyBatch(const std::uint8_t* data, std::size_t size, PacketEnemyBatch& p);
std::vector<std::uint8_t> packEvent(const PacketEvents& p);
bool unpackEvent(const std::uint8_t* data, std::size_t size, PacketEvents& p);

std::vector<std::uint8_t> packProgressSync(const PacketProgressSync& p);
bool unpackProgressSync(const std::uint8_t* data, std::size_t size, PacketProgressSync& p);

// Initializes ENet once (reference-counted, safe for tests and application).
bool netInit();
void netShutdown();

// --- ENet Client -------------------------------------------------------------
class NetClient {
public:
    NetClient();
    ~NetClient();
    NetClient(const NetClient&) = delete;
    NetClient& operator=(const NetClient&) = delete;

    bool connect(const std::string& address, std::uint16_t port, std::string* error = nullptr);
    void disconnect();

    enum class Status { Disconnected, Connecting, Connected };
    Status status() const { return status_; }
    int pingMs() const;

    struct Message {
        enum class Kind { Connected, Disconnected, Packet } kind = Kind::Packet;
        PacketKind packetKind = PacketKind::Hello;
        std::vector<std::uint8_t> data;
    };
    // Drains all pending ENet events (non-blocking).
    void poll(std::vector<Message>& out);
    // Waits up to waitMs milliseconds for the first event (for the updater running in its own thread).
    void pollWait(std::vector<Message>& out, int waitMs);
    bool send(const std::vector<std::uint8_t>& data, bool reliable);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Status status_ = Status::Disconnected;
};

// --- ENet Server -------------------------------------------------------------
class NetServer {
public:
    NetServer();
    ~NetServer();
    NetServer(const NetServer&) = delete;
    NetServer& operator=(const NetServer&) = delete;

    bool start(std::uint16_t port, std::string* error = nullptr);
    void stop();
    bool running() const;
    std::uint16_t port() const { return port_; }

    struct Message {
        enum class Kind { Connected, Disconnected, Packet } kind = Kind::Packet;
        int clientId = -1; // stable connection ID
        PacketKind packetKind = PacketKind::Hello;
        std::vector<std::uint8_t> data;
    };
    void poll(std::vector<Message>& out);
    // Waits up to waitMs milliseconds in kernel poll for packets (for low ping without CPU load).
    void pollWait(std::vector<Message>& out, int waitMs);
    bool sendTo(int clientId, const std::vector<std::uint8_t>& data, bool reliable);
    void flush();
    void disconnectClient(int clientId);
    int pingMs(int clientId) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::uint16_t port_ = 0;
};

inline constexpr int MAX_COOP_ROOMS = 12;

// An open online room as shown in the room list (Server: CoopServer::openRooms, Game: Co-op tab).
struct OpenRoomInfo {
    std::string code;
    std::string hostName;
    int players = 0;
    int maxPlayers = MAX_COOP_PLAYERS;
    bool inGame = false;
    int wave = 0;
    bool hardcore = false;
    bool isPvp1v1 = false;     // v17: 1v1 PvP room
    bool mirrorRandom = false; // v17: Mirror Random Weapon enabled
    bool fortress = false;     // v27: Operation Fortress room
};

// --- Status query without joining (M5d, step 14.5) ---------------------------
// What the co-op tab in the main menu shows about a server.
struct ServerStatus {
    enum class State : std::uint8_t {
        Unknown,     // never queried
        Querying,    // query in progress
        Reachable,   // server responded
        Unreachable, // no response in 3s, or address does not exist
    };
    State state = State::Unknown;
    bool done = false;    // query has finished (result will no longer change)
    bool hasInfo = false; // server provided player count and state (older servers do not)
    int pingMs = 0;       // connection handshake duration: one round-trip
    std::uint32_t version = 0;
    int players = 0, maxPlayers = 0;
    bool inGame = false, openMode = false;
    int wave = 0;
    std::string error;    // when unreachable: one-sentence reason
};

// Queries a server in the background (own thread) and never blocks the caller, even if
// the address must be resolved first or the server is silent.
class ServerQuery {
public:
    ServerQuery();
    ~ServerQuery();
    ServerQuery(const ServerQuery&) = delete;
    ServerQuery& operator=(const ServerQuery&) = delete;

    // Starts a new query; any still running is dropped.
    void start(const std::string& address, std::uint16_t port);
    // State of the running or last query.
    ServerStatus status() const;
    const std::string& address() const { return address_; }
    std::uint16_t port() const { return port_; }

    struct Shared;

private:
    std::shared_ptr<Shared> shared_;
    std::string address_;
    std::uint16_t port_ = 0;
};

} // namespace milly
