#pragma once
// AY2D/SimTileState.h — optional deterministic tile gameplay state.
//
// This is Sim-lane data. Rendering tile ids, UVs and animation state remain in
// Tilemap on the Present lane. The sparse map is ordered by row then column so
// iteration and checksums do not depend on allocator or hash-table behavior.

#include "AY2D/TileCoord.h"
#include "AYMath/Fixed.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>

namespace ayt::ay2d {

inline constexpr uint32_t kNoSimTileOverride =
    std::numeric_limits<uint32_t>::max();

struct SimTileState {
    // Product-defined scalar channel, for example durability, heat or wetness.
    ayt::math::Fixed32 scalar{};
    // Product-defined deterministic gameplay bits. AY2D assigns no meanings.
    uint32_t stateBits = 0;
    // Optional gameplay tile replacement (e.g. an intact tile becoming broken).
    uint32_t tileOverride = kNoSimTileOverride;

    [[nodiscard]] constexpr bool isDefault() const noexcept {
        return scalar.raw() == 0 && stateBits == 0
            && tileOverride == kNoSimTileOverride;
    }

    [[nodiscard]] friend constexpr bool operator==(const SimTileState&,
                                                    const SimTileState&) noexcept = default;
};

enum class SimTileCommandOp : uint8_t {
    ReplaceState = 0,
    AddScalar = 1,
    SetBits = 2,
    ClearBits = 3,
    SetTileOverride = 4,
    ClearTileOverride = 5,
    EraseState = 6,
};

struct SimTileCommand {
    // Unique within one peer's input frame. Commands apply in sequence order.
    uint32_t sequence = 0;
    TileCoord cell{};
    SimTileCommandOp operation = SimTileCommandOp::ReplaceState;
    ayt::math::Fixed32 scalar{};
    uint32_t stateBits = 0;
    uint32_t tileOverride = kNoSimTileOverride;
};

struct TileCoordRowMajorLess {
    [[nodiscard]] constexpr bool operator()(TileCoord lhs,
                                            TileCoord rhs) const noexcept {
        return lhs.y < rhs.y || (lhs.y == rhs.y && lhs.x < rhs.x);
    }
};

class SimTileWorld {
public:
    using StateMap = std::map<TileCoord, SimTileState, TileCoordRowMajorLess>;

    [[nodiscard]] const SimTileState* findState(TileCoord cell) const noexcept;
    [[nodiscard]] SimTileState stateAt(TileCoord cell) const noexcept;
    [[nodiscard]] size_t stateCount() const noexcept { return _states.size(); }
    [[nodiscard]] const StateMap& states() const noexcept { return _states; }

    void setState(TileCoord cell, SimTileState state);
    bool eraseState(TileCoord cell) noexcept;
    void clear() noexcept { _states.clear(); }
    void apply(const SimTileCommand& command);

    // FNV-1a over a canonical little-endian encoding of frame + sorted states.
    [[nodiscard]] uint64_t checksum(uint64_t completedFrame) const noexcept;

private:
    StateMap _states;
};

} // namespace ayt::ay2d
