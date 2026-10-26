#pragma once

#include "AY2D/FacilityNetwork2D.h"
#include "AY2D/MatterMixture2D.h"

#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

enum class MixtureFacilityCheckpointStatus2D : std::uint8_t {
    None, InvalidState, InvalidBytes, UnsupportedVersion, Capacity
};

/// Serialize a quiescent, same-dimension/tick mixture and facility pair.
/// Restore validates both into private owners, then publishes them together.
/// The host still owns atomic file replacement and gameplay port definitions.
[[nodiscard]] MixtureFacilityCheckpointStatus2D encodeMixtureFacilityCheckpoint2D(
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    std::vector<std::uint8_t>& out) noexcept;
[[nodiscard]] MixtureFacilityCheckpointStatus2D restoreMixtureFacilityCheckpoint2D(
    std::span<const std::uint8_t> bytes,
    MatterMixture2D& matter, FacilityNetwork2D& facility) noexcept;

} // namespace ayt::ay2d
