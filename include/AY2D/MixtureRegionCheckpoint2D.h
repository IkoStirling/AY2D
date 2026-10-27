#pragma once

#include "AY2D/MatterMixture2D.h"

#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

struct MixtureRegionSaveSource2D {
    std::uint64_t id = 0;
    std::uint64_t desiredTick = 0;
    const MatterMixture2D* grid = nullptr;
};

struct MixtureRegionRestoreTarget2D {
    std::uint64_t id = 0;
    MatterMixture2D* grid = nullptr;
    std::uint64_t* desiredTick = nullptr;
};

enum class MixtureRegionCheckpointStatus2D : std::uint8_t {
    None, Invalid, InvalidBytes, UnsupportedVersion, Capacity
};

/// Encode 1..256 regions, ordered by stable nonzero ID, with their scheduler
/// targets and complete independent AYMixture snapshots. Total decoded cells
/// are limited to two million and the byte record to 64 MiB. Output is
/// replaced only after every region succeeds. This performs no file I/O.
[[nodiscard]] MixtureRegionCheckpointStatus2D encodeMixtureRegionCheckpoint2D(
    std::span<const MixtureRegionSaveSource2D> sources,
    std::vector<std::uint8_t>& out) noexcept;

/// Restore exactly the saved set of region IDs into existing grid owners.
/// Every target must already have the saved dimensions and species table.
/// Decode and validate all candidate grids before swapping any grid or
/// desiredTick. The game owns outer content signatures, atomic slot writes,
/// facility state and cross-region links; the checksum only detects damage.
[[nodiscard]] MixtureRegionCheckpointStatus2D restoreMixtureRegionCheckpoint2D(
    std::span<const std::uint8_t> bytes,
    std::span<const MixtureRegionRestoreTarget2D> targets) noexcept;

} // namespace ayt::ay2d
