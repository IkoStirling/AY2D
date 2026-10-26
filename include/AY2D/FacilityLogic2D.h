#pragma once

#include "AY2D/TileCoord.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ayt::ay2d {

/// Cardinal port bits match FacilityPort2D. Output ports drive neighboring
/// input ports only when both faces are explicitly open.
enum class FacilityLogicGate2D : std::uint8_t {
    Source, Relay, And, Or, Not, Xor
};

struct FacilityLogicNode2D {
    std::uint64_t id = 0;
    TileCoord cell{};
    FacilityLogicGate2D gate = FacilityLogicGate2D::Relay;
    std::uint8_t inputPorts = 0, outputPorts = 0;
    bool sourceValue = false;
    bool outputValue = false; // Last committed tick; restored with the save.
    bool operator==(const FacilityLogicNode2D& other) const noexcept {
        return id == other.id && cell.x == other.cell.x
            && cell.y == other.cell.y && gate == other.gate
            && inputPorts == other.inputPorts
            && outputPorts == other.outputPorts
            && sourceValue == other.sourceValue
            && outputValue == other.outputValue;
    }
};

struct FacilityLogicSnapshot2D {
    std::uint32_t schema = 1, cols = 0, rows = 0;
    std::uint64_t tick = 0, topologyRevision = 0;
    std::vector<FacilityLogicNode2D> nodes; // Ascending ID.
};

enum class FacilityLogicError2D : std::uint8_t {
    None, Invalid, NotFound, Capacity, InvalidTick
};

struct FacilityLogicChange2D {
    std::uint64_t id = 0;
    bool output = false;
};

struct FacilityLogicStep2D {
    FacilityLogicError2D error = FacilityLogicError2D::None;
    std::uint64_t tick = 0, topologyRevision = 0;
    std::vector<FacilityLogicChange2D> changed; // Ascending node ID.
};

/// Bounded, single-owner automation network. Every gate samples the *previous*
/// committed outputs of adjacent connected nodes and publishes simultaneously.
/// A signal advances one link per tick, so cycles have defined behavior.
/// Use output(id) at the next game-owned boundary to configure resource nodes,
/// valves, doors or other game content; this class does not mutate them.
class FacilityLogicNetwork2D {
public:
    static constexpr std::uint32_t kMaxDimension = 1024;
    static constexpr std::size_t kMaxNodes = 4096;

    [[nodiscard]] FacilityLogicError2D initialize(std::uint32_t cols,
        std::uint32_t rows) noexcept;
    /// New nodes start with output=false. An existing node retains its last
    /// output when authoring changes, until the next successful step.
    [[nodiscard]] FacilityLogicError2D upsert(FacilityLogicNode2D node) noexcept;
    [[nodiscard]] FacilityLogicError2D erase(std::uint64_t id) noexcept;
    [[nodiscard]] FacilityLogicError2D setSource(std::uint64_t id,
        bool value) noexcept;
    [[nodiscard]] const FacilityLogicNode2D* node(std::uint64_t id) const noexcept;
    [[nodiscard]] bool output(std::uint64_t id) const noexcept;
    /// Requires a consecutive tick. Allocation failure leaves all state intact.
    [[nodiscard]] FacilityLogicStep2D step(std::uint64_t nextTick) noexcept;
    [[nodiscard]] FacilityLogicSnapshot2D snapshot() const;
    /// Validate schema, cells, ports and identities before replacing live state.
    [[nodiscard]] FacilityLogicError2D restore(
        const FacilityLogicSnapshot2D& state) noexcept;
    /// Publish an already validated candidate without allocation or callbacks.
    void swapState(FacilityLogicNetwork2D& other) noexcept;
    [[nodiscard]] std::uint64_t checksum() const noexcept;
    [[nodiscard]] std::uint64_t tick() const noexcept { return tick_; }
    [[nodiscard]] std::uint64_t topologyRevision() const noexcept {
        return topologyRevision_;
    }

private:
    std::uint32_t cols_ = 0, rows_ = 0;
    std::uint64_t tick_ = 0, topologyRevision_ = 0;
    std::vector<FacilityLogicNode2D> nodes_;
    [[nodiscard]] bool valid(const FacilityLogicNode2D& value) const noexcept;
};

} // namespace ayt::ay2d
