#pragma once

#include <AY2D/RoomAssembly2D.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

inline constexpr std::size_t kRoomAssemblyCooked2DHeaderBytes = 20;
inline constexpr std::size_t kRoomAssemblyCooked2DMaxBytes =
    4 * 1024 * 1024 + kRoomAssemblyCooked2DHeaderBytes;

/// Version-1 AYRM envelope: magic, LE version, LE JSON byte count,
/// LE FNV-1a checksum, followed by canonical validated schema-1 JSON.
/// This is a bounded runtime delivery format, not a save-game record.
/// Failure leaves output bytes unchanged.
[[nodiscard]] bool encodeRoomAssemblyCooked2D(
    const RoomAssemblyConfig2D& config, std::vector<std::uint8_t>& out,
    std::string& error);

/// Rejects truncation, trailing bytes, wrong version/checksum and invalid
/// schema/geometry before replacing the caller's config.
[[nodiscard]] bool decodeRoomAssemblyCooked2D(
    std::span<const std::uint8_t> bytes, RoomAssemblyConfig2D& out,
    std::string& error);

} // namespace ayt::ay2d::editor
