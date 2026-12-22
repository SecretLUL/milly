#include "core/coop_server.h"

#include "core/map.h"
#include "core/tick.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <vector>

namespace milly {

namespace {

inline constexpr float SOLO_PAUSE_TIMEOUT_SEC = 900.0f; // 15 minutes of inactivity in online solo pause

bool isEventForPlayer(const Event& e, int slot) {
    if (e.player < 0) return true;
    switch (e.kind) {
    case EventKind::Shot:
    case EventKind::ShotSuppressed:
    case EventKind::ShotgunShot:
    case EventKind::GrenadeLaunch:
    case EventKind::Impact:
    case EventKind::ExitHole:
    case EventKind::Explosion:
    case EventKind::EnemyShot:
    case EventKind::EnemyShotgun:
    case EventKind::EnemyMg:
    case EventKind::EnemyFootstep:
    case EventKind::EnemyLmg:
    case EventKind::EnemySmg:
    case EventKind::EnemySniper:
    case EventKind::EnemyGrenadeLauncher:
    case EventKind::EnemyKnife:
    case EventKind::EnemyStepHeavy:
    case EventKind::EnemyScream:
    case EventKind::EnemyPistol:
    case EventKind::ShieldHit:
    case EventKind::ShieldWindowHit:
    case EventKind::EnemyHit:
    case EventKind::EnemyDied:
    case EventKind::GrenadeThrow:
    case EventKind::GrenadeBounce:
    case EventKind::FlashBang:
    case EventKind::SmokeStart:
    case EventKind::HelmetHit:
    case EventKind::HelmetOff:
    case EventKind::WaveStart:
    case EventKind::WaveEnd:
    case EventKind::WaveRiskActive:
    case EventKind::Checkpoint:
    case EventKind::RoundOver:
    case EventKind::PlayerDowned:
    case EventKind::PlayerRevived:
    case EventKind::PlayerBledOut:
    case EventKind::KnifeSwing:
    case EventKind::KnifeHit:
    case EventKind::MolotovBreak:
    case EventKind::C4Stick:
    case EventKind::C4Detonate:
    case EventKind::ClaymorePlace:
    case EventKind::ClaymoreTrigger:
    case EventKind::StimUse:
    case EventKind::FieldCratePlace:
    case EventKind::FieldCrateUse:
    case EventKind::RocketLaunch:
    case EventKind::SpecialWaveAnnounce:
    case EventKind::ContractStart:
    case EventKind::ContractComplete:
    case EventKind::ContractFailed:
    case EventKind::LootRare:
    case EventKind::UavActive:
    case EventKind::MortarIncoming:
    case EventKind::MortarImpact:
    case EventKind::OverdriveActive:
    case EventKind::Ping:
    case EventKind::PyroFlame:
    case EventKind::PyroTankExplosion:
    case EventKind::EnemyDmr:
    case EventKind::PhantomTeleport:
    case EventKind::PhantomKatanaDraw:
    case EventKind::PhantomKatanaSlash:
    case EventKind::SentryDeploy:
    case EventKind::SentryLock:
    case EventKind::SentryShot:
    case EventKind::DroneExplosion:
    case EventKind::EmpExplosion:
    case EventKind::CryoBurst:
    case EventKind::ThrowingKnifeThrow:
    case EventKind::ThrowingKnifeStick:
    case EventKind::VexAnnounce:
    case EventKind::VexLanding:
    case EventKind::VexPhaseChange:
    case EventKind::VexLaserWarn:
    case EventKind::VexFlare:
    case EventKind::VexRocketSalvo:
    case EventKind::VexBlackoutHack:
    case EventKind::VexShieldOverload:
    case EventKind::VexShieldBreak:
    case EventKind::VexModuleDestroyed:
    case EventKind::VexExoJump:
    case EventKind::VexBodyguardCall:
    case EventKind::VexDefeated:
    // Scaffold 29.11.2026: world events of the new field equipment & killstreaks are heard/seen by everyone.
    case EventKind::MedicStationPlaced:
    case EventKind::MedicStationEnded:
    case EventKind::SpecialMagShot:
    case EventKind::AdrenalineStandUp:
    case EventKind::JammerPulseIncoming:
    case EventKind::JammerPulseHit:
    case EventKind::NapalmCall:
    case EventKind::NapalmImpact:
    case EventKind::NapalmBurn:
    case EventKind::PlayerSentryDeploy:
    case EventKind::PlayerSentryShot:
    case EventKind::PlayerSentryDestroyed:
    case EventKind::HunterDroneLaunch:
    case EventKind::HunterDroneExplosion:
    case EventKind::SuitOn:
    case EventKind::SuitOff:
    case EventKind::MinigunSpinup:
    case EventKind::MinigunShot:
    case EventKind::MinigunSpindown:
    case EventKind::PvpRoundStart:
    case EventKind::PvpOvertime:
    case EventKind::PvpRoundEnd:
    case EventKind::PvpMatchEnd:
    case EventKind::OverdriveVoteStart:
    case EventKind::OverdriveEngaged:
    case EventKind::EvacStart:
    case EventKind::EvacSuccess:
    case EventKind::ChaosMutatorAnnounce:
    case EventKind::MidWaveEventStart:
    case EventKind::MidWaveEventWarning:
    case EventKind::MidWaveEventEnd:
    case EventKind::ChainReactionBlast:
    case EventKind::ChainLightningArc:
    case EventKind::UpgradeShockwave:
    case EventKind::FocusFireBlast:
    case EventKind::MysteryCrateSpawn:
    case EventKind::MysteryCrateOpen:
    case EventKind::MysteryCrateTick:
    case EventKind::MysteryCrateResult:
    case EventKind::PeaShooterShot:
    case EventKind::DuelStart:
    case EventKind::DuelLeadChange:
    case EventKind::DuelFinalTick:
    case EventKind::DuelEnd:
    case EventKind::DuelRoast:
    case EventKind::TacticalNukeDetonate:
    case EventKind::CrownLost:
    case EventKind::DictatorChosen:
    case EventKind::VexCannonShot:
    case EventKind::K9Bark:
    case EventKind::K9Bite:
    case EventKind::K9Whine:
        return true;
    default:
        return e.player == slot;
    }
}

std::string toUpperCase(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string toLowerCase(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

int CoopServer::Room::playerCount() const {
    int n = 0;
    for (int p = 0; p < maxPlayers(); ++p) n += clients[static_cast<std::size_t>(p)].occupied ? 1 : 0;
    return n;
}

int CoopServer::Room::freeSlot() const {
    for (int p = 0; p < maxPlayers(); ++p) {
        if (!clients[static_cast<std::size_t>(p)].occupied) return p;
    }
    return -1;
}

int CoopServer::Room::findSlotForClient(int clientId) const {
    for (int p = 0; p < maxPlayers(); ++p) {
        if (clients[static_cast<std::size_t>(p)].occupied && clients[static_cast<std::size_t>(p)].clientId == clientId) {
            return p;
        }
    }
    return -1;
}

bool CoopServer::Room::isRoundEnded() const {
    if (!inGame || !game) return false;
    return isPvp1v1 ? (game->state().pvp.phase == PvpPhase::MatchEnd)
                    : (game->state().waves.phase == WavePhase::End);
}

std::string CoopServer::playerLockKey(const ClientSlot& c) {
    if (c.hasAccount && !c.accountId.empty()) return "k:" + c.accountId;
    if (!c.name.empty()) return "n:" + toLowerCase(c.name);
    return {};
}

void CoopServer::recordWaveLock(Room& room, const ClientSlot& c) {
    const std::string key = playerLockKey(c);
    if (key.empty()) return;
    if (std::find(room.lockedThisWave.begin(), room.lockedThisWave.end(), key) == room.lockedThisWave.end()) {
        room.lockedThisWave.push_back(key);
    }
}

bool CoopServer::hasWaveLock(const Room& room, const ClientSlot& c) {
    const std::string key = playerLockKey(c);
    if (key.empty()) return false;
    return std::find(room.lockedThisWave.begin(), room.lockedThisWave.end(), key) != room.lockedThisWave.end();
}

CoopServer::CoopServer(std::shared_ptr<const Values> values, bool allUnlocked, std::shared_ptr<AccountStore> accounts)
    : values_(std::move(values)), allUnlocked_(allUnlocked), accounts_(std::move(accounts)) {
    if (!accounts_) {
        // Classic single-room mode without accounts (local co-op server / existing tests).
        auto r = std::make_unique<Room>();
        r->code = "LOKAL";
        rooms_.push_back(std::move(r));
    }
}

CoopServer::~CoopServer() {
    stop();
}

bool CoopServer::start(std::uint16_t port, std::string* error) {
    return net_.start(port, error);
}

void CoopServer::stop() {
    // Save all running online progress before shutting down.
    for (auto& room : rooms_) {
        if (room->inGame && room->game) {
            for (int p = 0; p < room->maxPlayers(); ++p) {
                if (room->clients[static_cast<std::size_t>(p)].occupied) {
                    bookRoundEndForPlayer(*room, p, false);
                }
            }
        }
    }
    net_.stop();
    rooms_.clear();
    if (!accounts_) {
        auto r = std::make_unique<Room>();
        r->code = "LOKAL";
        rooms_.push_back(std::move(r));
    }
    updateRoomList();
}

bool CoopServer::inGame() const {
    for (const auto& r : rooms_) {
        if (r->inGame) return true;
    }
    return false;
}

int CoopServer::playerCount() const {
    int sum = 0;
    for (const auto& r : rooms_) sum += r->playerCount();
    return sum;
}

const Game* CoopServer::game() const {
    for (const auto& r : rooms_) {
        if (r->game) return r->game.get();
    }
    return nullptr;
}

std::vector<OpenRoomInfo> CoopServer::openRooms() const {
    std::lock_guard<std::mutex> lock(roomListMutex_);
    return openRoomsCache_;
}

bool CoopServer::accountActive(const std::string& accountId) const {
    std::lock_guard<std::mutex> lock(roomListMutex_);
    return std::find(activeAccountsCache_.begin(), activeAccountsCache_.end(), accountId) != activeAccountsCache_.end();
}

bool CoopServer::findClient(int clientId, std::size_t* roomIdx, int* slot) const {
    for (std::size_t i = 0; i < rooms_.size(); ++i) {
        const int p = rooms_[i]->findSlotForClient(clientId);
        if (p >= 0) {
            if (roomIdx) *roomIdx = i;
            if (slot) *slot = p;
            return true;
        }
    }
    return false;
}

CoopServer::Room* CoopServer::findRoomByCode(const std::string& code) {
    const std::string target = toUpperCase(code);
    for (auto& r : rooms_) {
        if (!r->isSolo && r->code == target) return r.get();
    }
    return nullptr;
}

CoopServer::Room* CoopServer::findOpenCoopRoom(bool fortress) {
    // Prefer open co-op rooms in the lobby first, then running (non-ended) rounds for late-joining.
    for (auto& r : rooms_) {
        if (!r->isSolo && !r->isPvp1v1 && r->fortress == fortress && !r->isPrivate && !r->inGame && r->freeSlot() >= 0) {
            return r.get();
        }
    }
    for (auto& r : rooms_) {
        if (!r->isSolo && !r->isPvp1v1 && r->fortress == fortress && !r->isPrivate && r->inGame &&
            !r->isRoundEnded() && r->freeSlot() >= 0) {
            return r.get();
        }
    }
    return nullptr;
}

CoopServer::Room* CoopServer::findOpenPvp1v1Room() {
    for (auto& r : rooms_) {
        if (r->isPvp1v1 && !r->isPrivate && !r->inGame && r->freeSlot() >= 0) return r.get();
    }
    return nullptr;
}

std::string CoopServer::generateRoomCode() const {
    static constexpr const char* CHARS = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    constexpr std::size_t COUNT = 32;
    for (int attempt = 0; attempt < 64; ++attempt) {
        std::uint8_t raw[4]{};
        if (!randomBytes(raw, sizeof raw)) {
            const auto t = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) +
                           static_cast<std::uint64_t>(attempt * 997);
            for (int i = 0; i < 4; ++i) raw[i] = static_cast<std::uint8_t>((t >> (i * 8)) & 0xFFu);
        }
        std::string code(4, 'A');
        for (int i = 0; i < 4; ++i) code[static_cast<std::size_t>(i)] = CHARS[raw[i] % COUNT];
        bool taken = false;
        for (const auto& r : rooms_) {
            if (r->code == code) taken = true;
        }
        if (!taken) return code;
    }
    return "R" + std::to_string(rooms_.size() + 1);
}

CoopServer::Room* CoopServer::createRoom(bool isSolo, bool isPrivate, bool isPvp1v1, bool fortress) {
    if (static_cast<int>(rooms_.size()) >= MAX_COOP_ROOMS) return nullptr;
    auto r = std::make_unique<Room>();
    r->isSolo = isSolo;
    r->isPvp1v1 = isPvp1v1;
    r->fortress = isPvp1v1 ? false : fortress;
    r->isPrivate = isSolo ? true : isPrivate;
    r->code = isSolo ? "SOLO" : generateRoomCode();
    Room* ptr = r.get();
    rooms_.push_back(std::move(r));
    return ptr;
}

void CoopServer::disconnectDuplicateAccount(const std::string& accountId) {
    if (accountId.empty()) return;
    for (auto& r : rooms_) {
        for (int p = 0; p < r->maxPlayers(); ++p) {
            ClientSlot& c = r->clients[static_cast<std::size_t>(p)];
            if (c.occupied && c.hasAccount && c.accountId == accountId) {
                const int oldClient = c.clientId;
                if (r->inGame && r->game) {
                    if (r->game->state().waves.phase == WavePhase::Combat) {
                        const PlayerState& sp = r->game->playerForSlot(p);
                        if (sp.dead || sp.downed || sp.bledOut) recordWaveLock(*r, c);
                    }
                    bookRoundEndForPlayer(*r, p, false);
                }
                c = ClientSlot{};
                if (r->game) r->game->removeCoopPlayer(p);
                net_.disconnectClient(oldClient);
                if (r->playerCount() == 0 && r->inGame) returnToLobby(*r);
                else sendLobbyState(*r);
            }
        }
    }
    cleanupRooms();
}

void CoopServer::updateRoomList() {
    std::vector<OpenRoomInfo> list;
    std::vector<std::string> activeAccounts;
    for (const auto& r : rooms_) {
        for (int p = 0; p < r->maxPlayers(); ++p) {
            const ClientSlot& cs = r->clients[static_cast<std::size_t>(p)];
            if (cs.occupied && cs.hasAccount && !cs.accountId.empty()) activeAccounts.push_back(cs.accountId);
        }
        if (r->isSolo || r->isPrivate) continue;
        if (r->isRoundEnded()) continue; // Do not offer ended rounds (summary countdown) for late-joining
        const int count = r->playerCount();
        if (count <= 0) continue;
        OpenRoomInfo info;
        info.code = r->code;
        info.players = count;
        info.maxPlayers = r->maxPlayers();
        info.inGame = r->inGame;
        info.wave = (r->inGame && r->game)
                        ? (r->isPvp1v1 ? static_cast<int>(r->game->state().pvp.round)
                                       : std::max(r->game->state().waves.wave, 0))
                        : 0;
        info.hardcore = r->hardcore;
        info.isPvp1v1 = r->isPvp1v1;
        info.mirrorRandom = r->mirrorRandom;
        info.fortress = r->fortress;
        for (int p = 0; p < r->maxPlayers(); ++p) {
            if (r->clients[static_cast<std::size_t>(p)].occupied) {
                info.hostName = r->clients[static_cast<std::size_t>(p)].name;
                break;
            }
        }
        list.push_back(std::move(info));
    }
    std::lock_guard<std::mutex> lock(roomListMutex_);
    openRoomsCache_ = std::move(list);
    activeAccountsCache_ = std::move(activeAccounts);
}

void CoopServer::cleanupRooms() {
    if (!accounts_) return; // Classic single-room always stays alive.
    rooms_.erase(std::remove_if(rooms_.begin(), rooms_.end(),
                                [](const std::unique_ptr<Room>& r) { return r->playerCount() == 0; }),
                 rooms_.end());
    updateRoomList();
}

// v15 (Player Profile): what a client requests as appearance is validated here: unknown IDs become the
// default part; with an account, everything that the server save has not yet unlocked is also stripped.
NetAppearance CoopServer::validateAppearance(const ClientSlot& c, const NetAppearance& desired) const {
    const bool strict = c.hasAccount && !allUnlocked_;
    const Appearance clean = effectiveAppearance(appearanceFromNet(*values_, desired), *values_, strict ? &c.progress : nullptr);
    const int level = c.hasAccount ? playerLevel(values_->progress, c.progress.playerXp).level
                                   : std::min<int>(desired.level, maxPlayerLevel(values_->progress));
    return appearanceToNet(*values_, clean, level);
}

void CoopServer::sendLobbyState(const Room& room) {
    PacketLobbyState ls;
    ls.inGame = room.inGame;
    ls.openMode = allUnlocked_;
    ls.roomPrivate = room.isPrivate;
    ls.hardcore = room.hardcore;
    ls.isPvp1v1 = room.isPvp1v1;
    ls.mirrorRandom = room.mirrorRandom;
    ls.fortress = room.fortress;
    ls.rematchVotesMask = room.rematchVotesMask;
    ls.roomCode = room.code;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
        LobbyPlayerInfo& info = ls.players[static_cast<std::size_t>(p)];
        info.occupied = c.occupied;
        if (!c.occupied) continue;
        info.name = c.name;
        info.primaryWeapon = static_cast<std::uint8_t>(c.loadout.primary);
        info.loadoutText = toTextEquipped(c.loadout); // max 512 chars in packet: only equipped weapons
        info.ready = c.ready;
        info.pingMs = static_cast<std::uint16_t>(std::clamp(net_.pingMs(c.clientId), 0, 9999));
        info.appearance = c.appearance;
        // With accounts, the server knows the level itself (level-ups also appear for teammates).
        if (c.hasAccount) {
            info.appearance.level =
                static_cast<std::uint8_t>(std::clamp(playerLevel(values_->progress, c.progress.playerXp).level, 0, 255));
        }
    }
    const auto data = packLobbyState(ls);
    for (int p = 0; p < room.maxPlayers(); ++p) {
        const ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
        if (c.occupied) net_.sendTo(c.clientId, data, true);
    }
}

void CoopServer::sendProgressSync(const ClientSlot& c, const std::vector<std::string>& messages, bool roundEnded) {
    if (!c.occupied || !c.hasAccount) return;
    PacketProgressSync p;
    p.progressText = toText(c.progress);
    p.messages = messages;
    p.roundEnded = roundEnded;
    net_.sendTo(c.clientId, packProgressSync(p), true);
}

void CoopServer::bookRoundEndForPlayer(Room& room, int slot, bool sendSync) {
    if (!accounts_ || allUnlocked_ || !room.game) return;
    ClientSlot& c = room.clients[static_cast<std::size_t>(slot)];
    if (!c.occupied || !c.hasAccount || c.roundBooked) return;
    const GameState gs = room.game->stateForPlayer(slot);
    if (room.isPvp1v1) {
        // PvP: kills, deaths, wins/losses, XP, and camos are already booked via ProgressEvent.
        // Only record per-weapon shots/hits without touching PvE wave rounds/bestWave stats!
        for (int wi = 0; wi < WEAPON_COUNT && wi < WEAPON_COUNTER_COUNT; ++wi) {
            WeaponProgress& wp = c.progress.weapons[static_cast<std::size_t>(wi)];
            wp.shots += gs.hud.weapons[static_cast<std::size_t>(wi)].shots;
            wp.hits += gs.hud.weapons[static_cast<std::size_t>(wi)].hits;
        }
    } else {
        const float ownPlaytime = std::max(gs.waves.time - c.joinedAtTime, 0.0f);
        recordRoundEnd(c.progress, *values_, gs.waves.wave, ownPlaytime, gs.hud);
    }
    c.roundBooked = true;
    c.progressChanged = false;
    std::string saveError;
    if (!accounts_->saveServerProgress(c.accountId, c.progress, &saveError)) {
        std::printf("[Server] WARNING: Progress for '%s' not saved: %s\n", c.accountId.c_str(), saveError.c_str());
        std::fflush(stdout);
    }
    if (sendSync) sendProgressSync(c, {}, true);
}

void CoopServer::saveRoomCheckpoint(Room& room, bool sendSync) {
    if (!accounts_ || allUnlocked_) return;
    for (int p = 0; p < room.maxPlayers(); ++p) {
        ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
        if (!c.occupied || !c.hasAccount || !c.progressChanged) continue;
        std::string saveError;
        if (accounts_->saveServerProgress(c.accountId, c.progress, &saveError)) {
            c.progressChanged = false;
        } else {
            std::printf("[Server] WARNING: Checkpoint for '%s' not saved: %s\n", c.accountId.c_str(), saveError.c_str());
            std::fflush(stdout);
        }
        if (sendSync) sendProgressSync(c, {}, false);
    }
}

void CoopServer::startNewRound(Room& room) {
    if (room.playerCount() <= 0) return;
    if (room.isPvp1v1 && room.playerCount() < 2) return; // 1v1 requires both players
    ++globalRoundCounter_;
    ++room.roundCounter;
    const auto time = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::uint64_t seed = (time ^ (globalRoundCounter_ * 0x9E3779B97F4A7C15ull)) | 1ull;

    Loadout dummy;
    if (room.isPvp1v1) {
        room.game = std::make_unique<Game>(buildKillhouseMap(), values_, seed, dummy);
        room.game->enablePvp1v1(room.mirrorRandom);
    } else {
        room.game = std::make_unique<Game>(buildIndustrialMap(room.fortress), values_, seed, dummy);
        room.game->enableCoop(true);
        room.game->setHardcore(room.hardcore);
    }
    room.roundSeed = seed;
    room.rematchVotesMask = 0;
    room.lockedThisWave.clear();
    room.paused = false;
    room.pauseSeconds = 0.0f;
    room.endedManually = false;
    room.ticksAfterEnd = 0;
    room.lastSavedWave = 0;
    for (int p = 0; p < room.maxPlayers(); ++p) {
        ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
        if (!c.occupied) continue;
        c.ready = false;
        c.hasInput = false;
        c.input = Input{};
        c.lastReceivedSeq = 0;
        c.lastProcessedSeq = 0;
        c.lagTick = 0;
        c.inputQueue.clear();
        c.emptyTicks = 0;
        c.joinedAtTime = 0.0f;
        c.roundBooked = false;
        c.progressChanged = false;
        if (c.hasAccount && !allUnlocked_) {
            c.loadout = effectiveLoadout(c.loadout, *values_, &c.progress);
        }
        room.game->addCoopPlayer(p, c.name, c.loadout, false);
    }
    if (room.isPvp1v1) {
        room.game->startPvpMatch();
        for (int p = 0; p < room.maxPlayers(); ++p) {
            ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
            if (!c.occupied) continue;
            c.input.yaw = room.game->pvpSpawnYaw(p, room.game->state().pvp.sidesSwapped);
            c.input.pitch = 0.0f;
            c.pvpRoundStartTick = room.game->coopTick();
            c.pvpSpawnLookGraceTicks = std::clamp(net_.pingMs(c.clientId) / 16 + 18, 18, 36);
        }
    } else if (!accounts_) {
        if (testOptions_.killstreaksReady) room.game->testMakeCoopFieldAndKillstreaksReady();
        if (testOptions_.testEnemies) room.game->testSetCoopTestEnemies();
    }
    room.inGame = true;
    room.endWaitTime = 0.0f;

    for (int p = 0; p < room.maxPlayers(); ++p) {
        const ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
        if (!c.occupied) continue;
        PacketRoundStart rs;
        rs.seed = seed;
        rs.openMode = allUnlocked_;
        rs.ownSlot = static_cast<std::int8_t>(p);
        rs.isSolo = room.isSolo;
        rs.hardcore = room.hardcore;
        rs.isPvp1v1 = room.isPvp1v1;
        rs.mirrorRandom = room.mirrorRandom;
        rs.fortress = room.fortress;
        net_.sendTo(c.clientId, packRoundStart(rs), true);
        if (room.isPvp1v1) sendImmediateSnapshot(room, p);
    }
    sendLobbyState(room);
    updateRoomList();
    std::printf("[Server] Room %s (%s): Round #%llu started (%d players, seed %llu)\n",
                room.code.c_str(), room.isPvp1v1 ? "PvP 1v1" : (room.isSolo ? "Solo" : "Coop"),
                static_cast<unsigned long long>(globalRoundCounter_), room.playerCount(),
                static_cast<unsigned long long>(seed));
    std::fflush(stdout);
}

void CoopServer::returnToLobby(Room& room) {
    if (room.inGame && room.game) {
        for (int p = 0; p < room.maxPlayers(); ++p) {
            if (room.clients[static_cast<std::size_t>(p)].occupied) {
                bookRoundEndForPlayer(room, p, true);
            }
        }
    }
    room.inGame = false;
    room.rematchVotesMask = 0;
    room.paused = false;
    room.pauseSeconds = 0.0f;
    room.endedManually = false;
    room.ticksAfterEnd = 0;
    room.roundSeed = 1;
    room.lockedThisWave.clear();
    room.game.reset();
    room.endWaitTime = 0.0f;
    for (ClientSlot& c : room.clients) c.ready = false;
    sendLobbyState(room);
    updateRoomList();
    std::printf("[Server] Room %s: Back in lobby (%d players)\n", room.code.c_str(), room.playerCount());
    std::fflush(stdout);
}

bool CoopServer::loadUpdateSource(const std::string& folder, std::string* error) {
    return update_.load(folder, error);
}

void CoopServer::handleMessage(const NetServer::Message& msg) {
    if (msg.kind == NetServer::Message::Kind::Connected) {
        std::printf("[Server] Connection #%d received\n", msg.clientId);
        std::fflush(stdout);
        return;
    }
    if (msg.kind == NetServer::Message::Kind::Disconnected) {
        std::size_t roomIdx = 0;
        int slot = -1;
        bool removedAny = false;
        while (findClient(msg.clientId, &roomIdx, &slot)) {
            removedAny = true;
            Room& room = *rooms_[roomIdx];
            ClientSlot& c = room.clients[static_cast<std::size_t>(slot)];
            std::printf("[Server] Player '%s' (Room %s, Slot %d) disconnected\n", c.name.c_str(), room.code.c_str(), slot);
            std::fflush(stdout);
            if (room.inGame && room.game) {
                if (room.isPvp1v1) {
                    // Mid-match opponent disconnect cancels 1v1 (no win counted, earned kill XP kept).
                    if (room.game->state().pvp.phase != PvpPhase::MatchEnd) {
                        room.game->cancelPvpMatch();
                    }
                    bookRoundEndForPlayer(room, slot, false);
                } else {
                    if (room.game->state().waves.phase == WavePhase::Combat) {
                        const PlayerState& sp = room.game->playerForSlot(slot);
                        if (sp.dead || sp.downed || sp.bledOut) recordWaveLock(room, c);
                    }
                    bookRoundEndForPlayer(room, slot, false);
                }
            }
            c = ClientSlot{};
            room.rematchVotesMask &= static_cast<std::uint8_t>(~(1u << slot));
            if (room.game) room.game->removeCoopPlayer(slot);
            if (room.playerCount() == 0 && room.inGame) {
                returnToLobby(room);
            } else {
                if (room.isPvp1v1 && room.inGame && room.game) {
                    // Notify remaining player immediately of cancellation & book their earned XP.
                    for (int q = 0; q < room.maxPlayers(); ++q) {
                        if (room.clients[static_cast<std::size_t>(q)].occupied) {
                            bookRoundEndForPlayer(room, q, true);
                            sendImmediateSnapshot(room, q);
                        }
                    }
                }
                sendLobbyState(room);
            }
        }
        if (removedAny) cleanupRooms();
        return;
    }
    if (msg.kind != NetServer::Message::Kind::Packet) return;

    // Self-updater (M5d, step 17): independent of game version & account.
    if (handleUpdateRequest(net_, msg, &update_)) return;

    if (msg.packetKind == PacketKind::Hello) {
        PacketHello h;
        if (!unpackHello(msg.data.data(), msg.data.size(), h)) return;
        if (findClient(msg.clientId, nullptr, nullptr)) {
            // Already registered on this connection: never allocate a second slot.
            return;
        }
        PacketWelcome w;
        if (h.version != NET_PROTOCOL_VERSION) {
            w.accepted = false;
            w.reason = "Wrong game version (server expects protocol v" + std::to_string(NET_PROTOCOL_VERSION) +
                       "). Please close Milly and restart Milly.exe to download the update automatically.";
            net_.sendTo(msg.clientId, packWelcome(w), true);
            net_.disconnectClient(msg.clientId);
            return;
        }

        GameTicketData ticketData;
        AccountProfile profile;
        bool hasAccount = false;
        if (accounts_) {
            if (!accounts_->redeemGameTicket(h.ticket, &ticketData)) {
                w.accepted = false;
                w.reason = "Login expired or invalid. Please log in again.";
                net_.sendTo(msg.clientId, packWelcome(w), true);
                net_.disconnectClient(msg.clientId);
                return;
            }
            if (!accounts_->loadProfile(ticketData.accountId, &profile)) {
                w.accepted = false;
                w.reason = "Save could not be loaded on the server.";
                net_.sendTo(msg.clientId, packWelcome(w), true);
                net_.disconnectClient(msg.clientId);
                return;
            }
            hasAccount = true;
            // The same account cannot play in two rooms simultaneously.
            disconnectDuplicateAccount(ticketData.accountId);
        }

        // Determine target room.
        Room* room = nullptr;
        if (!accounts_) {
            if (h.wantPvp1v1) {
                for (auto& r : rooms_) {
                    if (r->isPvp1v1) {
                        room = r.get();
                        break;
                    }
                }
                if (!room) {
                    room = createRoom(false, false, true);
                    if (room) room->code = "PVP1";
                }
            } else {
                for (auto& r : rooms_) {
                    if (!r->isPvp1v1 && r->fortress == h.wantFortress) {
                        room = r.get();
                        break;
                    }
                }
                if (!room) {
                    room = createRoom(false, false, false, h.wantFortress);
                    if (room && h.wantFortress) room->code = "FORT";
                }
            }
        } else if (ticketData.mode == GameModeRequest::Solo) {
            room = createRoom(true, true, false, ticketData.fortress);
            if (room) room->hardcore = ticketData.hardcore;
        } else if (ticketData.mode == GameModeRequest::CoopCreate) {
            room = createRoom(false, ticketData.isPrivate, false, ticketData.fortress);
            if (room) room->hardcore = ticketData.hardcore;
        } else if (ticketData.mode == GameModeRequest::Pvp1v1Create) {
            room = createRoom(false, ticketData.isPrivate, true, false);
            if (room) room->mirrorRandom = ticketData.mirrorRandom;
        } else if (ticketData.mode == GameModeRequest::Pvp1v1Join) {
            if (!ticketData.roomCode.empty()) {
                room = findRoomByCode(ticketData.roomCode);
                if (!room || !room->isPvp1v1) {
                    w.accepted = false;
                    w.reason = "1v1 PvP room '" + toUpperCase(ticketData.roomCode) + "' was not found.";
                    net_.sendTo(msg.clientId, packWelcome(w), true);
                    net_.disconnectClient(msg.clientId);
                    return;
                }
            } else {
                room = findOpenPvp1v1Room();
                if (!room) room = createRoom(false, false, true, false);
            }
        } else {
            if (!ticketData.roomCode.empty()) {
                room = findRoomByCode(ticketData.roomCode);
                if (!room || room->isPvp1v1) {
                    w.accepted = false;
                    w.reason = "Room '" + toUpperCase(ticketData.roomCode) + "' was not found.";
                    net_.sendTo(msg.clientId, packWelcome(w), true);
                    net_.disconnectClient(msg.clientId);
                    return;
                }
            } else {
                room = findOpenCoopRoom(ticketData.fortress);
                if (!room) room = createRoom(false, false, false, ticketData.fortress);
            }
        }

        if (!room) {
            w.accepted = false;
            w.reason = "All game rooms on the server are currently full. Please wait a moment.";
            net_.sendTo(msg.clientId, packWelcome(w), true);
            net_.disconnectClient(msg.clientId);
            return;
        }
        if (room->isPvp1v1 && room->inGame) {
            w.accepted = false;
            w.reason = "This 1v1 match is already in progress.";
            net_.sendTo(msg.clientId, packWelcome(w), true);
            net_.disconnectClient(msg.clientId);
            return;
        }
        if (room->isRoundEnded()) {
            w.accepted = false;
            w.reason = "This round has just ended. Please wait briefly until the lobby is open again.";
            net_.sendTo(msg.clientId, packWelcome(w), true);
            net_.disconnectClient(msg.clientId);
            return;
        }
        const int slot = room->freeSlot();
        if (slot < 0) {
            w.accepted = false;
            w.reason = "This room is already full (maximum " + std::to_string(room->maxPlayers()) + " players).";
            net_.sendTo(msg.clientId, packWelcome(w), true);
            net_.disconnectClient(msg.clientId);
            return;
        }

        ClientSlot& c = room->clients[static_cast<std::size_t>(slot)];
        c = ClientSlot{};
        c.occupied = true;
        c.clientId = msg.clientId;
        c.hasAccount = hasAccount;
        if (hasAccount) {
            c.accountId = profile.accountId;
            c.name = profile.displayName;
            c.progress = std::move(profile.progress);
            Loadout desired = h.loadoutText.empty() ? profile.builds.current : loadoutFromText(h.loadoutText);
            sanitize(desired, *values_);
            c.loadout = allUnlocked_ ? desired : effectiveLoadout(desired, *values_, &c.progress);
        } else {
            c.name = h.name.empty() ? ("Player " + std::to_string(slot + 1)) : h.name;
            c.loadout = loadoutFromText(h.loadoutText);
            sanitize(c.loadout, *values_);
        }
        // v15 (Player Profile): validate desired appearance. With an account, the server save counts
        // (locked items are stripped); without an account, only unknown parts are stripped.
        c.appearance = validateAppearance(c, h.hasAppearance ? h.appearance
                                                             : appearanceToNet(*values_, hasAccount ? profile.builds.appearance : Appearance{}, 0));

        w.accepted = true;
        w.ownSlot = static_cast<std::int8_t>(slot);
        w.openMode = allUnlocked_;
        w.isSolo = room->isSolo;
        w.withAccount = hasAccount;
        w.roomPrivate = room->isPrivate;
        w.roomCode = room->code;
        w.isPvp1v1 = room->isPvp1v1;
        w.mirrorRandom = room->mirrorRandom;
        w.fortress = room->fortress;
        net_.sendTo(msg.clientId, packWelcome(w), true);
        if (hasAccount) sendProgressSync(c, {}, false);

        std::printf("[Server] Player '%s' connected in room %s (%s, slot %d)\n",
                    c.name.c_str(), room->code.c_str(),
                    room->isPvp1v1 ? "PvP 1v1" : (room->isSolo ? "Solo" : "Coop"), slot);
        std::fflush(stdout);

        if (room->isSolo) {
            // Online-Solo starts directly without a lobby intermediate step!
            startNewRound(*room);
        } else if (room->inGame && room->game) {
            const WavePhase ph = room->game->state().waves.phase;
            c.joinedAtTime = room->game->state().waves.time;
            // True late-joiners enter alive immediately (even mid-combat, with spawn protection);
            // only those who were already downed/bled out in the same wave and disconnected wait as spectators.
            const bool spectator = (ph == WavePhase::Combat && hasWaveLock(*room, c));
            room->game->addCoopPlayer(slot, c.name, c.loadout, spectator);
            if (!accounts_ && testOptions_.killstreaksReady) {
                room->game->testMakeCoopFieldAndKillstreaksReady(slot);
            }
            // Order for late-joiners: first LobbyState (loadouts/skins of all teammates + info to all),
            // then RoundStart with the real round seed, then immediate first snapshot (reliable, no wave-0 flicker).
            sendLobbyState(*room);
            PacketRoundStart rs;
            rs.seed = room->roundSeed;
            rs.openMode = allUnlocked_;
            rs.ownSlot = static_cast<std::int8_t>(slot);
            rs.isSolo = false;
            rs.hardcore = room->hardcore;
            rs.fortress = room->fortress;
            net_.sendTo(msg.clientId, packRoundStart(rs), true);
            sendImmediateSnapshot(*room, slot);
            updateRoomList();
            std::printf("[Server] Player '%s' joined running round in room %s (slot %d, wave %d, %s)\n",
                        c.name.c_str(), room->code.c_str(), slot, room->game->state().waves.wave,
                        spectator ? "spectator" : "active immediately");
            std::fflush(stdout);
        } else {
            sendLobbyState(*room);
            updateRoomList();
        }
        return;
    }

    // Status query without joining.
    if (msg.packetKind == PacketKind::StatusRequest) {
        if (!unpackStatusRequest(msg.data.data(), msg.data.size())) return;
        PacketStatusResponse a;
        a.players = static_cast<std::uint8_t>(std::min(playerCount(), 255));
        a.maxPlayers = static_cast<std::uint8_t>(accounts_ ? MAX_COOP_ROOMS * MAX_COOP_PLAYERS : MAX_COOP_PLAYERS);
        a.inGame = inGame();
        a.openMode = allUnlocked_;
        a.accountRequired = accounts_ != nullptr;
        a.activeRooms = static_cast<std::uint8_t>(std::min(rooms_.size(), static_cast<std::size_t>(255)));
        int maxWave = 0;
        for (const auto& r : rooms_) {
            if (r->inGame && r->game) maxWave = std::max(maxWave, r->game->state().waves.wave);
        }
        a.wave = static_cast<std::uint16_t>(maxWave);
        net_.sendTo(msg.clientId, packStatusResponse(a), true);
        net_.flush();
        return;
    }

    std::size_t roomIdx = 0;
    int slot = -1;
    if (!findClient(msg.clientId, &roomIdx, &slot)) return;
    Room& room = *rooms_[roomIdx];
    ClientSlot& c = room.clients[static_cast<std::size_t>(slot)];

    if (msg.packetKind == PacketKind::AppearanceUpdate) {
        // v15: new appearance (e.g. changed in the lobby): validate and broadcast to everyone in the room.
        NetAppearance desired;
        if (!unpackAppearanceUpdate(msg.data.data(), msg.data.size(), desired)) return;
        c.appearance = validateAppearance(c, desired);
        sendLobbyState(room);
        return;
    }
    if (msg.packetKind == PacketKind::LoadoutUpdate) {
        std::string text;
        if (!unpackLoadoutUpdate(msg.data.data(), msg.data.size(), text)) return;
        Loadout next = loadoutFromText(text);
        sanitize(next, *values_);
        if (c.hasAccount && !allUnlocked_) {
            next = effectiveLoadout(next, *values_, &c.progress);
        }
        c.loadout = next;
        if (room.inGame && room.game && !room.isPvp1v1) {
            const WavePhase ph = room.game->state().waves.phase;
            if (ph == WavePhase::Prep || ph == WavePhase::End) {
                room.game->setCoopLoadout(slot, c.loadout);
            } else if (room.game->consumePendingLoadoutDrop(slot)) {
                // v4.0 Warzone Loadout Drop: swap weapons/perks mid-round while preserving overclock, cash, K9 & streak.
                room.game->applyLoadoutDrop(slot, c.loadout);
            }
        }
        sendLobbyState(room);
    } else if (msg.packetKind == PacketKind::LobbyAction) {
        PacketLobbyAction a;
        if (!unpackLobbyAction(msg.data.data(), msg.data.size(), a)) return;
        if (room.inGame) {
            // Online-Solo: real pause on Esc (pauses only this single solo room).
            if (a.setPaused && room.isSolo) {
                room.paused = a.paused;
                if (!room.paused) room.pauseSeconds = 0.0f;
                return;
            }
            // "End round" in Online-Solo (or in pause): ends round, books & saves immediately.
            if (a.endRound && room.isSolo && room.game) {
                room.paused = false;
                if (room.game->state().waves.phase != WavePhase::End) {
                    room.game->endRoundNow(); // applies on the next tick (right in stepRoom)
                    room.endedManually = true;
                    room.ticksAfterEnd = 0;
                }
                bookRoundEndForPlayer(room, slot, true);
                sendRoundData(room);
                return;
            }
            // Online-Solo "Play Again" directly from the summary.
            if (a.start && room.isSolo && room.game && room.game->state().waves.phase == WavePhase::End) {
                bookRoundEndForPlayer(room, slot, false);
                startNewRound(room);
                return;
            }
            // 1v1 PvP Rematch vote at MatchEnd: starts a fresh match as soon as both players vote.
            if (a.rematchVote && room.isPvp1v1 && room.game &&
                room.game->state().pvp.phase == PvpPhase::MatchEnd && slot >= 0 && slot < 2) {
                room.rematchVotesMask |= static_cast<std::uint8_t>(1u << slot);
                if (room.playerCount() == 2 && (room.rematchVotesMask & 0x03u) == 0x03u) {
                    for (int p = 0; p < 2; ++p) bookRoundEndForPlayer(room, p, false);
                    startNewRound(room);
                } else {
                    sendLobbyState(room);
                }
                return;
            }
            if (a.backToLobby && !room.isSolo && room.isRoundEnded()) {
                returnToLobby(room);
            }
            return;
        }
        if (a.setHardcore && !room.isPvp1v1) {
            int host = -1;
            for (int p = 0; p < room.maxPlayers(); ++p) {
                if (room.clients[static_cast<std::size_t>(p)].occupied) {
                    host = p;
                    break;
                }
            }
            if (slot == host) {
                room.hardcore = a.hardcore;
                sendLobbyState(room);
                updateRoomList();
            }
            return;
        }
        if (a.setFortress && !room.isPvp1v1) {
            int host = -1;
            for (int p = 0; p < room.maxPlayers(); ++p) {
                if (room.clients[static_cast<std::size_t>(p)].occupied) {
                    host = p;
                    break;
                }
            }
            if (slot == host) {
                room.fortress = a.fortress;
                sendLobbyState(room);
                updateRoomList();
            }
            return;
        }
        if (a.setMirrorRandom && room.isPvp1v1) {
            int host = -1;
            for (int p = 0; p < room.maxPlayers(); ++p) {
                if (room.clients[static_cast<std::size_t>(p)].occupied) {
                    host = p;
                    break;
                }
            }
            if (slot == host) {
                room.mirrorRandom = a.mirrorRandom;
                sendLobbyState(room);
                updateRoomList();
            }
            return;
        }
        c.ready = a.ready;
        const int minStartPlayers = room.isPvp1v1 ? 2 : 1;
        bool allReady = room.playerCount() >= minStartPlayers;
        for (int p = 0; p < room.maxPlayers(); ++p) {
            const ClientSlot& cs = room.clients[static_cast<std::size_t>(p)];
            if (cs.occupied && !cs.ready) allReady = false;
        }
        if ((a.start && room.playerCount() >= minStartPlayers) || allReady) {
            startNewRound(room);
        } else {
            sendLobbyState(room);
        }
    } else if (msg.packetKind == PacketKind::ClientInput) {
        PacketClientInput ce;
        if (!unpackClientInput(msg.data.data(), msg.data.size(), ce)) return;
        if (room.paused) return; // Paused Online-Solo room ignores inputs
        c.spectatorSlot = ce.spectatorSlot;
        std::vector<ClientInputEntry> list = ce.history;
        list.push_back({ce.seq, ce.targetTick, ce.input, ce.targetTickFrac});
        std::sort(list.begin(), list.end(), [](const ClientInputEntry& a, const ClientInputEntry& b) {
            return static_cast<std::int32_t>(a.seq - b.seq) < 0;
        });
        // Never merge KEY_FIRE onto foreign view angles / targetTick; preserve KEY_PLATE & KEY_WEAPON_KNIFE.
        constexpr std::uint32_t ACTION_KEYS = BTN_JUMP | BTN_RELOAD | BTN_FIRE_MODE |
                                              BTN_UNDERBARREL | BTN_KNIFE | BTN_GRENADE | BTN_TACTICAL |
                                              BTN_PLATE | BTN_WEAPON_1 | BTN_WEAPON_2 | BTN_WEAPON_3 |
                                              BTN_WEAPON_SWAP | BTN_EQUIP_KNIFE | BTN_WAVE_RISK |
                                              BTN_FIELD_UPGRADE | BTN_PING | BTN_STREAK_1 | BTN_STREAK_2 |
                                              BTN_STREAK_3 | BTN_DETONATE_C4 | BTN_CHOICE_MASK;
        // The game counts its inputs and starts at 1 again on every new round. After "Play Again" in Online-Solo,
        // however, inputs with the high sequence numbers of the old round still arrive (the client keeps sending until
        // it learns about the new round). Therefore: a number far behind the last one is not a late packet (those are
        // at most a few numbers behind), but the restart of counting, and it applies.
        constexpr std::int32_t SEQ_RESTART = 30; // half a second
        for (const ClientInputEntry& entry : list) {
            if (entry.seq == 0) continue;
            const std::int32_t diff = static_cast<std::int32_t>(entry.seq - c.lastReceivedSeq);
            const bool restart = c.lastReceivedSeq != 0 && diff < -SEQ_RESTART;
            const bool isNewer = c.lastReceivedSeq == 0 || diff > 0 || restart;
            if (!isNewer) continue;
            if (restart) c.inputQueue.clear(); // anything still waiting from the old count no longer applies
            c.lastReceivedSeq = entry.seq;
            c.inputQueue.push_back(entry);
            while (c.inputQueue.size() > 10) {
                const ClientInputEntry old = c.inputQueue.front();
                c.inputQueue.pop_front();
                c.inputQueue.front().input.buttons =
                    mergeInputChoice(c.inputQueue.front().input.buttons, old.input.buttons & ACTION_KEYS);
                if (old.input.hasNapalmOrder && !c.inputQueue.front().input.hasNapalmOrder) {
                    c.inputQueue.front().input.hasNapalmOrder = true;
                    c.inputQueue.front().input.napalmX = old.input.napalmX;
                    c.inputQueue.front().input.napalmZ = old.input.napalmZ;
                    c.inputQueue.front().input.napalmDir = old.input.napalmDir;
                }
                if (old.input.hasFortressCmd && !c.inputQueue.front().input.hasFortressCmd) {
                    c.inputQueue.front().input.hasFortressCmd = true;
                    c.inputQueue.front().input.fortressCmd = old.input.fortressCmd;
                    c.inputQueue.front().input.fortressArg0 = old.input.fortressArg0;
                    c.inputQueue.front().input.fortressArg1 = old.input.fortressArg1;
                }
            }
        }
    }
}

void CoopServer::sendSnapshotToPlayer(Room& room, int slot, std::uint32_t sTick, std::uint32_t barrelMask,
                                      const std::vector<PacketSnapshot::EnemyEntry>& inlineEnemies, bool hasEnemyBatch,
                                      bool reliable) {
    if (!room.game || slot < 0 || slot >= room.maxPlayers()) return;
    const ClientSlot& c = room.clients[static_cast<std::size_t>(slot)];
    if (!c.occupied) return;
    const GameState& base = room.game->state();
    const Game::PlayerSnapshotData sd = room.game->playerSnapshotData(slot);
    const HudState& hud = *sd.hud;
    PacketSnapshot snap;
    snap.serverTick = sTick;
    snap.ackedSeq = c.lastProcessedSeq;
    snap.waves = base.waves;
    snap.waves.shots = sd.shots;
    snap.waves.hits = sd.hits;
    snap.player = *sd.player;
    snap.weapon = *sd.weapon;
    snap.stowedWeapon = *sd.stowedWeapon;
    snap.weaponSlots = *sd.weaponSlots;
    snap.weaponCount = sd.weaponCount;
    snap.activeWeapon = sd.activeWeapon;
    snap.kills = hud.kills;
    snap.headshots = hud.headshots;
    snap.xpTotal = hud.xpTotal;
    snap.streak = hud.streak;
    snap.bestStreak = hud.bestStreak;
    snap.medals = hud.medals;
    snap.longestHit = hud.longestHit;
    snap.damage = hud.damageSum;
    snap.revives = sd.revives;
    snap.assists = hud.assists;
    snap.saviorKills = hud.saviorKills;
    snap.explosionKills = hud.explosionKills;
    snap.specialistKills = hud.specialistKills;
    snap.damageTaken = static_cast<int>(hud.damageTaken + 0.5f);
    snap.weaponCounters = hud.weapons;
    snap.flashbang = hud.flashblind;
    snap.earRinging = hud.tinnitus;
    room.game->buildTeammateList(slot, snap.teammates);
    snap.enemies = inlineEnemies;
    snap.hasEnemyBatch = hasEnemyBatch;
    snap.grenades = base.grenades;
    snap.smoke = base.smoke;
    snap.barrelsStandingMask = barrelMask;
    snap.loot = base.loot;
    snap.helmets = base.helmets;
    snap.firePatches = base.fireZones;
    snap.worldObjects = base.worldObjects;
    snap.pings = base.pings;
    snap.mortarTargets = base.mortarTargets;
    snap.sentries = base.sentries;
    snap.vex = base.vex;
    snap.hasFieldKs = !base.fieldKs.empty(); // v14: data itself comes in PacketFieldKsWorld
    snap.hasOverdrive = !base.overdrive.empty() || hasOverdrivePlayer(sd.player->overdrive); // v18: OverdriveWorld
    snap.hasBaseWorld = !base.fortress.empty(); // v27: Operation Fortress world comes in PacketBaseWorld
    if (room.isPvp1v1) {
        snap.pvp = room.game->pvpStateForPlayer(slot);
    }
    if (sd.player->bledOut) {
        if (c.spectatorSlot >= 0 && c.spectatorSlot < MAX_COOP_PLAYERS && c.spectatorSlot != slot) {
            snap.spectator = room.game->spectatorStateForSlot(c.spectatorSlot);
        }
        if (!snap.spectator.active) {
            for (int q = 0; q < room.maxPlayers(); ++q) {
                if (q == slot || !room.clients[static_cast<std::size_t>(q)].occupied) continue;
                snap.spectator = room.game->spectatorStateForSlot(q);
                if (snap.spectator.active) break;
            }
        }
    }
    // Send OverdriveWorld before Snapshot so reliable transitions (e.g. Evacuation victory -> WavePhase::End)
    // already have the matching Overdrive state buffered when applySnapshot() runs.
    if (snap.hasOverdrive) {
        PacketOverdriveWorld ow;
        ow.serverTick = sTick;
        ow.world = base.overdrive;
        ow.player = room.game->overdrivePlayerForSlot(slot);
        const auto owData = packOverdriveWorld(ow);
        lastSnapBytes_ = std::max(lastSnapBytes_, owData.size());
        net_.sendTo(c.clientId, owData, reliable);
    }
    const auto snapData = packSnapshot(snap);
    lastSnapBytes_ = std::max(lastSnapBytes_, snapData.size());
    net_.sendTo(c.clientId, snapData, reliable);
}

void CoopServer::sendImmediateSnapshot(Room& room, int slot) {
    if (!room.game || slot < 0 || slot >= room.maxPlayers()) return;
    const ClientSlot& c = room.clients[static_cast<std::size_t>(slot)];
    if (!c.occupied) return;
    const GameState& base = room.game->state();
    const std::uint32_t sTick = room.game->coopTick();
    std::uint32_t barrelMask = 0;
    for (std::size_t i = 0; i < base.barrels.size() && i < 32; ++i) {
        if (base.barrels[i].standing) barrelMask |= (1u << i);
    }
    std::vector<PacketSnapshot::EnemyEntry> inlineEnemies;
    std::vector<PacketSnapshot::EnemyEntry> overflowEnemies;
    inlineEnemies.reserve(SNAPSHOT_INLINE_ENEMY_CAP);
    for (std::size_t i = 0; i < base.soldiers.size(); ++i) {
        if (!base.soldiers[i].alive) continue;
        if (inlineEnemies.size() < SNAPSHOT_INLINE_ENEMY_CAP) {
            inlineEnemies.push_back({static_cast<std::uint16_t>(i), base.soldiers[i]});
        } else {
            overflowEnemies.push_back({static_cast<std::uint16_t>(i), base.soldiers[i]});
        }
    }
    // Reliable on channel 0 right after PacketRoundStart, so the late-joiner immediately receives the exact world state.
    if (!base.fieldKs.empty()) {
        PacketFieldKsWorld fk;
        fk.serverTick = sTick;
        fk.world = base.fieldKs;
        const auto fkData = packFieldKsWorld(fk);
        lastSnapBytes_ = std::max(lastSnapBytes_, fkData.size());
        net_.sendTo(c.clientId, fkData, true);
    }
    if (!base.fortress.empty()) {
        PacketBaseWorld bw;
        bw.serverTick = sTick;
        bw.world = base.fortress;
        const auto bwData = packBaseWorld(bw);
        lastSnapBytes_ = std::max(lastSnapBytes_, bwData.size());
        net_.sendTo(c.clientId, bwData, true);
    }
    if (!overflowEnemies.empty()) {
        PacketEnemyBatch eb;
        eb.serverTick = sTick;
        eb.enemies = overflowEnemies;
        const auto ebData = packEnemyBatch(eb);
        lastSnapBytes_ = std::max(lastSnapBytes_, ebData.size());
        net_.sendTo(c.clientId, ebData, true);
    }
    sendSnapshotToPlayer(room, slot, sTick, barrelMask, inlineEnemies, !overflowEnemies.empty(), true);
}

void CoopServer::sendRoundData(Room& room) {
    if (!room.game) return;
    const std::uint32_t sTick = room.game->coopTick();
    const bool sendSnapshotNow = (tickCounter_ % 2 == 0); // 30 Hz snapshots

    const GameState& base = room.game->state();
    const auto& allEvents = room.game->events();
    const auto& allProgress = room.game->progressEvents();

    std::vector<Tracer> newTracers;
    for (const Tracer& sp : base.tracers) {
        if (sp.age < static_cast<float>(TICK_DURATION) * 0.5f) newTracers.push_back(sp);
    }

    std::uint32_t barrelMask = 0;
    for (std::size_t i = 0; i < base.barrels.size() && i < 32; ++i) {
        if (base.barrels[i].standing) barrelMask |= (1u << i);
    }

    // v14 (Scaffold 29.11.2026): world-wide block of the new field equipment & killstreaks, packed once for everyone,
    // in its own (unreliable) packet alongside the snapshot – only when something is present.
    std::vector<std::uint8_t> fieldKsData;
    if (sendSnapshotNow && !base.fieldKs.empty()) {
        PacketFieldKsWorld fk;
        fk.serverTick = sTick;
        fk.world = base.fieldKs;
        fieldKsData = packFieldKsWorld(fk);
        lastSnapBytes_ = std::max(lastSnapBytes_, fieldKsData.size());
    }

    // v27: Operation Fortress world (sectors, pads, break readiness), packed once per room.
    std::vector<std::uint8_t> baseWorldData;
    if (sendSnapshotNow && !base.fortress.empty()) {
        PacketBaseWorld bw;
        bw.serverTick = sTick;
        bw.world = base.fortress;
        baseWorldData = packBaseWorld(bw);
        lastSnapBytes_ = std::max(lastSnapBytes_, baseWorldData.size());
    }

    // v27 MTU split: at most SNAPSHOT_INLINE_ENEMY_CAP (20) enemies inline in Snapshot;
    // overflow enemies (21..64) ride in a single room-shared PacketEnemyBatch (< 1,350 B MTU).
    std::vector<PacketSnapshot::EnemyEntry> inlineEnemies;
    std::vector<std::uint8_t> enemyBatchData;
    if (sendSnapshotNow) {
        inlineEnemies.reserve(SNAPSHOT_INLINE_ENEMY_CAP);
        std::vector<PacketSnapshot::EnemyEntry> overflowEnemies;
        for (std::size_t i = 0; i < base.soldiers.size(); ++i) {
            if (!base.soldiers[i].alive) continue;
            if (inlineEnemies.size() < SNAPSHOT_INLINE_ENEMY_CAP) {
                inlineEnemies.push_back({static_cast<std::uint16_t>(i), base.soldiers[i]});
            } else {
                overflowEnemies.push_back({static_cast<std::uint16_t>(i), base.soldiers[i]});
            }
        }
        if (!overflowEnemies.empty()) {
            PacketEnemyBatch eb;
            eb.serverTick = sTick;
            eb.enemies = std::move(overflowEnemies);
            enemyBatchData = packEnemyBatch(eb);
            lastSnapBytes_ = std::max(lastSnapBytes_, enemyBatchData.size());
        }
    }

    for (int p = 0; p < room.maxPlayers(); ++p) {
        ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
        if (!c.occupied) continue;

        // Authoritative progress booking directly on the server (100% cheat-proof!).
        std::vector<std::string> serverMessages;
        if (c.hasAccount && !allUnlocked_ && !allProgress.empty()) {
            for (const ProgressEvent& f : allProgress) {
                if (f.player < 0 || f.player == p) {
                    const auto msgs = recordProgressEvent(c.progress, *values_, f);
                    c.progressChanged = true;
                    for (const ProgressNotice& fm : msgs) serverMessages.push_back(fm.text);
                }
            }
            if (!serverMessages.empty()) {
                // Save to disk immediately & notify client (level-up, camo, challenge).
                if (accounts_) {
                    accounts_->saveServerProgress(c.accountId, c.progress);
                    c.progressChanged = false;
                }
                sendProgressSync(c, serverMessages, false);
            }
        }

        PacketEvents ep;
        ep.serverTick = sTick;
        room.game->takeCoopPopups(p, ep.killFeed, ep.xp, ep.awards, ep.damage, ep.detected,
                                  ep.hitMarker, ep.hitKill, ep.hitHead, ep.hitArmor, ep.damageFlash);
        for (const Event& e : allEvents) {
            if (isEventForPlayer(e, p)) ep.events.push_back(e);
        }
        ep.tracers = newTracers;
        // In account mode only the server books — client receives the finished state via ProgressSync.
        if (!c.hasAccount) {
            for (const ProgressEvent& f : allProgress) {
                if (f.player < 0 || f.player == p) ep.progress.push_back(f);
            }
        }
        const bool hasEvent = !ep.events.empty() || !ep.tracers.empty() || !ep.killFeed.empty() || !ep.xp.empty() ||
                              !ep.awards.empty() || !ep.damage.empty() || !ep.detected.empty() ||
                              !ep.progress.empty() || ep.hitMarker || ep.damageFlash > 0.0f;
        if (hasEvent) {
            net_.sendTo(c.clientId, packEvent(ep), true);
        }

        if (sendSnapshotNow) {
            if (!fieldKsData.empty()) net_.sendTo(c.clientId, fieldKsData, false);
            if (!baseWorldData.empty()) net_.sendTo(c.clientId, baseWorldData, false);
            if (!enemyBatchData.empty()) net_.sendTo(c.clientId, enemyBatchData, false);
            sendSnapshotToPlayer(room, p, sTick, barrelMask, inlineEnemies, !enemyBatchData.empty(), false);
        }
    }
}

void CoopServer::stepRoom(Room& room) {
    if (!room.inGame) {
        if (tickCounter_ % 30 == 0 && room.playerCount() > 0) sendLobbyState(room);
        return;
    }
    if (!room.game) return;

    if (room.paused && room.isSolo) {
        room.pauseSeconds += static_cast<float>(TICK_DURATION);
        if (room.pauseSeconds >= SOLO_PAUSE_TIMEOUT_SEC) {
            std::printf("[Server] Solo room ended after 15 min pause (progress saved).\n");
            std::fflush(stdout);
            for (int p = 0; p < room.maxPlayers(); ++p) {
                ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
                if (!c.occupied) continue;
                bookRoundEndForPlayer(room, p, true);
                const int cid = c.clientId;
                c = ClientSlot{};
                net_.disconnectClient(cid);
            }
            room.inGame = false;
            room.game.reset();
        }
        return;
    }

    // Ended solo round: keep ticking/flushing snapshots for half a second (long enough for round-end
    // and final events/base state to reach the player), then stand still until "Play Again" or disconnect.
    constexpr int TICKS_TO_STANDSTILL = 30;
    if (room.isSolo && room.game->state().waves.phase == WavePhase::End) {
        if (room.ticksAfterEnd >= TICKS_TO_STANDSTILL) return;
        ++room.ticksAfterEnd;
    }

    constexpr std::uint32_t HOLD_KEYS = BTN_FORWARD | BTN_BACK | BTN_LEFT | BTN_RIGHT | BTN_CROUCH |
                                        BTN_SPRINT | BTN_AIM | BTN_PLATE;
    constexpr std::uint32_t ACTION_KEYS = BTN_JUMP | BTN_RELOAD | BTN_FIRE_MODE |
                                          BTN_UNDERBARREL | BTN_KNIFE | BTN_GRENADE | BTN_TACTICAL |
                                          BTN_PLATE | BTN_WEAPON_1 | BTN_WEAPON_2 | BTN_WEAPON_3 |
                                          BTN_WEAPON_SWAP | BTN_EQUIP_KNIFE | BTN_WAVE_RISK |
                                          BTN_FIELD_UPGRADE | BTN_PING | BTN_STREAK_1 | BTN_STREAK_2 |
                                          BTN_STREAK_3 | BTN_DETONATE_C4 | BTN_CHOICE_MASK;
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{};
    std::array<std::uint32_t, MAX_COOP_PLAYERS> lagTick{};
    std::array<std::uint8_t, MAX_COOP_PLAYERS> lagFrac{};
    const std::uint8_t prevPvpRound = room.isPvp1v1 ? room.game->state().pvp.round : 0;
    const PvpPhase prevPvpPhase = room.isPvp1v1 ? room.game->state().pvp.phase : PvpPhase::Off;

    for (int p = 0; p < room.maxPlayers(); ++p) {
        ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
        if (!c.occupied) continue;
        room.game->setCoopPing(p, net_.pingMs(c.clientId));
        if (!c.inputQueue.empty()) {
            ClientInputEntry e = c.inputQueue.front();
            c.inputQueue.pop_front();
            // Catch up only if neither the skipped nor the next tick fires or carries an authoritative one-shot order.
            if (c.inputQueue.size() > 1 && (e.input.buttons & BTN_FIRE) == 0 &&
                (c.inputQueue.front().input.buttons & BTN_FIRE) == 0 &&
                !e.input.hasFortressCmd && !c.inputQueue.front().input.hasFortressCmd &&
                !e.input.hasNapalmOrder && !c.inputQueue.front().input.hasNapalmOrder) {
                const std::uint32_t saved = e.input.buttons & ACTION_KEYS;
                e = c.inputQueue.front();
                c.inputQueue.pop_front();
                e.input.buttons = mergeInputChoice(e.input.buttons, saved);
            }
            c.input = e.input;
            c.lastProcessedSeq = e.seq;
            c.lagTick = e.targetTick;
            c.hasInput = true;
            c.emptyTicks = 0;
            if (room.isPvp1v1 && c.pvpSpawnLookGraceTicks > 0) {
                if (c.pvpRoundStartTick > 0 &&
                    static_cast<std::int32_t>(e.targetTick - c.pvpRoundStartTick) >= 0) {
                    c.pvpSpawnLookGraceTicks = 0;
                } else {
                    --c.pvpSpawnLookGraceTicks;
                    const float sy = room.game->pvpSpawnYaw(p, room.game->state().pvp.sidesSwapped);
                    c.input.yaw = sy;
                    c.input.pitch = 0.0f;
                }
            }
            inputs[static_cast<std::size_t>(p)] = c.input;
            active[static_cast<std::size_t>(p)] = true;
            lagTick[static_cast<std::size_t>(p)] = c.lagTick;
            lagFrac[static_cast<std::size_t>(p)] = e.targetTickFrac;
        } else if (c.hasInput) {
            ++c.emptyTicks;
            Input cont = c.input;
            cont.hasFortressCmd = false;
            cont.hasNapalmOrder = false;
            // On 1-2 ticks of UDP jitter, do not interrupt ongoing full-auto fire (only holds already-pressed KEY_FIRE,
            // never creates a new edge for semi-auto). Release safely after 2 empty ticks.
            const std::uint32_t holdMask =
                (c.emptyTicks <= 2) ? (HOLD_KEYS | BTN_FIRE) : (HOLD_KEYS & ~BTN_PLATE);
            cont.buttons &= holdMask;
            if (room.isPvp1v1 && c.pvpSpawnLookGraceTicks > 0) {
                --c.pvpSpawnLookGraceTicks;
                cont.yaw = room.game->pvpSpawnYaw(p, room.game->state().pvp.sidesSwapped);
                cont.pitch = 0.0f;
                c.input.yaw = cont.yaw;
                c.input.pitch = 0.0f;
            }
            inputs[static_cast<std::size_t>(p)] = cont;
            active[static_cast<std::size_t>(p)] = true;
            lagTick[static_cast<std::size_t>(p)] = c.lagTick;
        } else if (room.isPvp1v1 && c.pvpSpawnLookGraceTicks > 0) {
            --c.pvpSpawnLookGraceTicks;
        }
    }
    const WavePhase prevWavePhase = room.game->state().waves.phase;
    room.game->stepCoop(inputs, active, lagTick, lagFrac);
    const bool pvpRoundReset =
        room.isPvp1v1 && (room.game->state().pvp.round != prevPvpRound ||
                          (prevPvpPhase != PvpPhase::Freeze && room.game->state().pvp.phase == PvpPhase::Freeze));
    const bool waveEndedNow = !room.isPvp1v1 && prevWavePhase != WavePhase::End &&
                              room.game->state().waves.phase == WavePhase::End;
    if (pvpRoundReset) {
        const std::uint32_t roundTick = room.game->coopTick();
        for (int p = 0; p < room.maxPlayers(); ++p) {
            ClientSlot& c = room.clients[static_cast<std::size_t>(p)];
            if (!c.occupied) continue;
            c.inputQueue.clear();
            c.hasInput = false;
            c.emptyTicks = 0;
            c.input = Input{};
            c.input.yaw = room.game->pvpSpawnYaw(p, room.game->state().pvp.sidesSwapped);
            c.input.pitch = 0.0f;
            c.pvpRoundStartTick = roundTick;
            c.pvpSpawnLookGraceTicks = std::clamp(net_.pingMs(c.clientId) / 16 + 14, 14, 36);
        }
    }
    sendRoundData(room);
    if (pvpRoundReset || waveEndedNow) {
        for (int p = 0; p < room.maxPlayers(); ++p) {
            if (room.clients[static_cast<std::size_t>(p)].occupied) {
                sendImmediateSnapshot(room, p);
            }
        }
    }

    if (room.isPvp1v1) {
        if (room.game->state().pvp.phase == PvpPhase::MatchEnd) {
            for (int p = 0; p < room.maxPlayers(); ++p) {
                if (room.clients[static_cast<std::size_t>(p)].occupied) {
                    bookRoundEndForPlayer(room, p, true);
                }
            }
            if (room.endWaitTime == 0.0f) updateRoomList();
            room.endWaitTime += static_cast<float>(TICK_DURATION);
            if (room.endWaitTime >= 45.0f) returnToLobby(room);
        }
        return;
    }

    // Checkpoint saving after each completed wave (against internet outages).
    const WaveState& wz = room.game->state().waves;
    if (wz.phase == WavePhase::Combat) {
        for (int p = 0; p < room.maxPlayers(); ++p) {
            const ClientSlot& cs = room.clients[static_cast<std::size_t>(p)];
            if (!cs.occupied) continue;
            if (room.game->playerForSlot(p).bledOut) {
                recordWaveLock(room, cs);
            }
        }
    } else if (wz.phase == WavePhase::Break) {
        if (!room.lockedThisWave.empty()) room.lockedThisWave.clear();
    }
    if (wz.phase == WavePhase::Break && wz.wave > room.lastSavedWave) {
        room.lastSavedWave = wz.wave;
        saveRoomCheckpoint(room, true);
        updateRoomList();
    } else if (wz.phase == WavePhase::Combat && wz.wave > room.lastSavedWave) {
        updateRoomList();
    }

    // Round end: book & save immediately, then in co-op return to lobby after 30 s.
    if (wz.phase == WavePhase::End) {
        for (int p = 0; p < room.maxPlayers(); ++p) {
            if (room.clients[static_cast<std::size_t>(p)].occupied) {
                bookRoundEndForPlayer(room, p, true);
            }
        }
        if (!room.isSolo) {
            if (room.endWaitTime == 0.0f) updateRoomList();
            room.endWaitTime += static_cast<float>(TICK_DURATION);
            if (room.endWaitTime >= 30.0f) returnToLobby(room);
        }
    }
}

void CoopServer::step() {
    const auto t0 = std::chrono::steady_clock::now();
    ++tickCounter_;
    std::vector<NetServer::Message> messages;
    net_.poll(messages);
    for (const auto& msg : messages) handleMessage(msg);

    for (std::size_t i = 0; i < rooms_.size(); ++i) {
        stepRoom(*rooms_[i]);
    }
    cleanupRooms();
    net_.flush();

    const float tickMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    maxTickMs_ = std::max(maxTickMs_, tickMs);
    if (tickCounter_ % 900 == 0 && playerCount() > 0) {
        std::printf("[Server] Status: %zu rooms, %d players, Snap max %zu B, maxTick %.2f ms\n",
                    rooms_.size(), playerCount(), lastSnapBytes_, maxTickMs_);
        std::fflush(stdout);
        lastSnapBytes_ = 0;
        maxTickMs_ = 0.0f;
    }
}

void CoopServer::listen(int waitMs) {
    if (waitMs <= 0) return;
    std::vector<NetServer::Message> messages;
    net_.pollWait(messages, waitMs);
    for (const auto& msg : messages) handleMessage(msg);
    net_.flush();
}

} // namespace milly
