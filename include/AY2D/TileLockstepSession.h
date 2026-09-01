#pragma once
// AY2D/TileLockstepSession.h — frame-indexed deterministic tile input session.

#include "AY2D/SimTileState.h"

#include <cstdint>
#include <map>
#include <vector>

namespace ayt::ay2d {

struct TileInputFrame {
    uint64_t frame = 0;
    uint32_t peerId = 0;
    std::vector<SimTileCommand> commands;
};

struct TileLockstepConfig {
    uint32_t peerCount = 1;
    uint32_t maxBufferedFrames = 8;
    uint32_t maxCommandsPerPeerFrame = 4096;
};

enum class TileInputSubmitResult : uint8_t {
    Accepted = 0,
    InvalidPeer,
    PastFrame,
    TooFarAhead,
    DuplicatePeerFrame,
    TooManyCommands,
    DuplicateSequence,
};

enum class TileAdvanceResult : uint8_t {
    Advanced = 0,
    WaitingForPeers,
};

class TileLockstepSession {
public:
    explicit TileLockstepSession(TileLockstepConfig config = {});

    [[nodiscard]] TileInputSubmitResult submit(TileInputFrame input);
    [[nodiscard]] bool canAdvance() const noexcept;
    [[nodiscard]] TileAdvanceResult advance();

    [[nodiscard]] uint64_t nextFrame() const noexcept { return _nextFrame; }
    [[nodiscard]] uint64_t completedFrameCount() const noexcept { return _nextFrame; }
    [[nodiscard]] uint64_t lastChecksum() const noexcept { return _lastChecksum; }
    [[nodiscard]] const TileLockstepConfig& config() const noexcept { return _config; }

    [[nodiscard]] SimTileWorld& world() noexcept { return _world; }
    [[nodiscard]] const SimTileWorld& world() const noexcept { return _world; }

private:
    using PeerFrames = std::map<uint32_t, std::vector<SimTileCommand>>;

    TileLockstepConfig _config{};
    uint64_t _nextFrame = 0;
    uint64_t _lastChecksum = 0;
    std::map<uint64_t, PeerFrames> _pending;
    SimTileWorld _world;
};

} // namespace ayt::ay2d
