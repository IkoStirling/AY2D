#pragma once

#include "AY2D/FacilityNetwork2D.h"
#include "AY2D/MatterGrid2D.h"

#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

enum class MatterFacilityChannel2D : std::uint8_t { Gas, Liquid };
enum class MatterFacilityDirection2D : std::uint8_t { Intake, Outlet };

/// Bind one dedicated zero-storage facility node to one matter channel/cell.
/// Each (cell,channel) may appear once in an exchange. Resource IDs may be
/// game-authored, but a resource may not mix Gas and Liquid endpoints.
struct MatterFacilityPort2D {
    std::uint64_t nodeId = 0;
    TileCoord cell{};
    MatterFacilityChannel2D channel = MatterFacilityChannel2D::Gas;
    MatterFacilityDirection2D direction = MatterFacilityDirection2D::Intake;
    std::uint32_t maxPerTick = 0;
};

struct MatterFacilityOptions2D {
    TileCoord gravity{0, 1};
    bool directed = false;
    std::span<const FacilityTransportEdge2D> edges{};
    const MatterPhaseRule2D* phase = nullptr; // Borrowed only for this call.
    /// Signed abstract thermal energy carried per unit of routed mass.
    /// Uniform across this exchange so mixed conduit paths conserve energy.
    /// Bounded to [-1'000'000, 1'000'000]; default zero preserves old behavior.
    std::int64_t heatPerUnit = 0;
};

enum class MatterFacilityError2D : std::uint8_t {
    None, Invalid, InvalidTick, Capacity, Matter, Facility, Imbalanced
};

struct MatterFacilityResult2D {
    MatterFacilityError2D error = MatterFacilityError2D::None;
    MatterStep2D matter;
    FacilityStep2D facility;
    std::uint64_t intake = 0, outlet = 0;
    std::uint64_t conduitHeatMoved = 0; // Absolute energy carried, counted once.
    std::vector<ChunkCoord> dirtyChunks; // Natural and endpoint changes.
};

/// One fixed-step publication across a finite matter region and a dedicated
/// zero-storage conduit. Natural matter movement (and optional phase change)
/// runs first on a candidate grid; intake production/outlet demand are then
/// derived from its cells and settled through the facility network. The step
/// commits only if every produced unit reaches an outlet, preserving matter
/// mass and optional uniformly carried heat. An invalid port, inaccessible
/// outlet, spill or any step failure leaves
/// both tick owners unchanged. Game content owns pumps, valves and endpoint IDs.
[[nodiscard]] MatterFacilityResult2D exchangeMatterFacility2D(
    MatterGrid2D& matter, FacilityNetwork2D& facility,
    std::uint64_t nextTick, std::span<const MatterFacilityPort2D> ports,
    MatterFacilityOptions2D options = {}) noexcept;

} // namespace ayt::ay2d
