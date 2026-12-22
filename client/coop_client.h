// Co-op client controller for rendering:
// manages ENet connection, lobby, client-side prediction, smooth server reconciliation,
// snapshot interpolation, and local ragdolls.
#pragma once

#include "core/build.h"
#include "core/input.h"
#include "core/net.h"
#include "core/world.h"

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace milly {

class CoopClient {
public:
    enum class Phase { Off, Connecting, Lobby, InGame };

    CoopClient() = default;
    ~CoopClient() { disconnect(); }

    bool connect(const std::string& address, std::uint16_t port, const std::string& name, const Loadout& loadout,
                 const std::string& ticket = {}, bool wantPvp1v1 = false, bool wantFortress = false);
    void disconnect();

    void sendLoadout(const Loadout& loadout);
    // Player profile (v15): own appearance. Stored before connecting (sent in Hello); while connected,
    // changes are sent to the server immediately. Safe to call every frame.
    void setAppearance(const NetAppearance& appearance);
    void setReady(bool ready);
    void sendHardcore(bool hardcore);
    void sendFortress(bool fortress);
    void sendMirrorRandom(bool mirrorRandom);
    void voteRematch();
    void startRound();
    void returnToLobby();
    void setSoloPause(bool paused);
    void endRoundOnServer();
    void restartSolo();

    // Processes incoming network packets. Must be called every frame.
    void updateNetwork(World* world, double timeSec);

    // Executes one 60 Hz client tick in-game (send input + local prediction + network data).
    void stepInGame(World& world, const Input& input);

    // Applies an already-buffered first snapshot immediately after world creation (late-join).
    bool applyFirstSnapshotImmediately(World& world);

    // Updates renderServerTick_ & renderServerTickFrac_ before the 60 Hz input ticks,
    // so shots report the exact rendered server tick (including sub-tick).
    void updateRenderTick(double timeSec);

    // Interpolates enemies, teammates, and grenades in time for smooth 165-330 FPS rendering
    // and records the exact rendered server tick for lag compensation when firing.
    void interpolateForFrame(WorldState& state, double timeSec);

    void setSpectatorSlot(int slot) { spectatorSlot_ = slot; }
    std::uint8_t renderServerTickFrac() const { return renderServerTickFrac_; }

    Phase phase() const { return phase_; }
    bool isActive() const { return phase_ != Phase::Off; }
    bool isInGame() const { return phase_ == Phase::InGame; }
    bool allUnlocked() const { return allUnlocked_; }
    bool isSolo() const { return isSolo_; }
    bool withAccount() const { return withAccount_; }
    bool isRoomPrivate() const { return isRoomPrivate_; }
    const std::string& roomCode() const { return roomCode_; }
    int ownSlot() const { return ownSlot_; }
    int pingMs() const { return net_.pingMs(); }
    bool isReady() const { return ready_; }
    bool isHardcore() const { return hardcore_; }
    bool isFortress() const { return fortress_; }
    bool isPvp1v1() const { return isPvp1v1_; }
    bool isMirrorRandom() const { return mirrorRandom_; }
    std::uint8_t rematchVotesMask() const { return lobby_.rematchVotesMask; }
    bool consumePvpLookSnap(float& yawOut, float& pitchOut);
    const std::string& error() const { return error_; }
    const std::string& statusText() const { return statusText_; }
    const PacketLobbyState& lobby() const { return lobby_; }
    std::uint64_t roundSeed() const { return roundSeed_; }

    // One-shot signals for main.cpp:
    bool consumeRoundStarted();
    bool consumeReturnedToLobby();
    bool consumeConnectionLost();
    bool consumeProgressSync(PacketProgressSync& out);
    struct TeammateChange {
        std::string name;
        bool joined = true;
    };
    bool consumeTeammateChange(TeammateChange& out);

private:
    struct PredictionPoint {
        std::uint32_t seq = 0;
        Vec3 pos;
    };
    struct SnapshotPoint {
        double time = 0.0;
        PacketSnapshot snap;
    };

    void applySnapshot(World& world, const PacketSnapshot& snap);
    void applyEvents(World& world, const PacketEvents& ep);
    bool computeInterpWindow(double timeSec, const SnapshotPoint*& a, const SnapshotPoint*& b, float& t);

    NetClient net_;
    Phase phase_ = Phase::Off;
    std::string address_;
    std::uint16_t port_ = NET_DEFAULT_PORT;
    std::string name_ = "Player";
    std::string loadoutText_;
    NetAppearance appearance_;
    std::string ticket_;
    std::string error_;
    std::string statusText_;

    int ownSlot_ = -1;
    bool allUnlocked_ = false;
    bool isSolo_ = false;
    bool isPvp1v1_ = false;
    bool wantPvp1v1_ = false;
    bool fortress_ = false;
    bool wantFortress_ = false;
    bool mirrorRandom_ = false;
    bool withAccount_ = false;
    bool isRoomPrivate_ = false;
    std::string roomCode_;
    bool ready_ = false;
    bool hardcore_ = false;
    bool pvpLookSnapPending_ = false;
    float pvpLookSnapYaw_ = 0.0f;
    float pvpLookSnapPitch_ = 0.0f;
    int lastAppliedPvpMirrorRound_ = -1;
    std::uint64_t roundSeed_ = 1;
    PacketLobbyState lobby_;
    std::deque<PacketProgressSync> progressSyncQueue_;
    std::deque<TeammateChange> teammateChangeQueue_;

    bool sigRoundStarted_ = false;
    bool sigReturnedToLobby_ = false;
    bool sigDisconnected_ = false;

    std::uint32_t nextSeq_ = 1;
    std::uint32_t lastServerTick_ = 0;
    std::uint32_t renderServerTick_ = 0;
    std::uint8_t renderServerTickFrac_ = 0;
    int spectatorSlot_ = -1;
    bool hasServerClock_ = false;
    double serverClockOffset_ = 0.0;
    std::uint32_t lastWeaponActionSeq_ = 0;
    std::uint32_t lastShotSeq_ = 0;
    std::uint32_t lastShotLeftSeq_ = 0;
    bool wasReloading_ = false;
    std::array<PredictionPoint, 128> prediction_{};
    std::deque<ClientInputEntry> inputHistory_;
    std::deque<SnapshotPoint> snapBuffer_;
    std::vector<Vec3> enemyMove_; // last movement direction per enemy slot (visual only)
    bool hasSnapshot_ = false;
    bool newSnapshotArrived_ = false;
    PacketSnapshot lastSnap_;
    PacketFieldKsWorld lastFieldKs_;
    PacketOverdriveWorld lastOverdrive_;
    PacketBaseWorld lastBaseWorld_;
    PacketEnemyBatch lastEnemyBatch_;
    std::vector<Event> pendingNetEvents_;
    std::vector<ProgressEvent> pendingNetProgress_;
};

} // namespace milly
