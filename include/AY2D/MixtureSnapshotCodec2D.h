#pragma once

#include "AY2D/MatterMixture2D.h"

#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

enum class MixtureSnapshotCodecStatus2D : std::uint8_t {
    None, InvalidSnapshot, InvalidBytes, UnsupportedVersion, Capacity
};

/// Versioned little-endian storage for one complete finite mixture snapshot.
/// Default cells use run-length encoding; all other cells are literal runs.
/// The trailing FNV-1a checksum detects corruption, not malicious edits.
/// Outputs are replaced only after full validation. No file I/O is performed.
[[nodiscard]] MixtureSnapshotCodecStatus2D encodeMixtureSnapshot2D(
    const MixtureSnapshot2D& snapshot, std::vector<std::uint8_t>& out) noexcept;
[[nodiscard]] MixtureSnapshotCodecStatus2D decodeMixtureSnapshot2D(
    std::span<const std::uint8_t> bytes, MixtureSnapshot2D& out) noexcept;

} // namespace ayt::ay2d
