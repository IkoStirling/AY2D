#include <AY2DEditor/RoomAssemblyCook2D.h>
#include <AY2DEditor/RoomAssemblyDocument2D.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

namespace ayt::ay2d::editor {
namespace {

void append32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void append64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

std::uint32_t read32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(bytes[offset + i]) << (8 * i);
    return value;
}

std::uint64_t read64(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i)
        value |= static_cast<std::uint64_t>(bytes[offset + i]) << (8 * i);
    return value;
}

std::uint64_t checksum(std::span<const std::uint8_t> bytes) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const auto byte : bytes)
        hash = (hash ^ byte) * 1099511628211ull;
    return hash;
}

} // namespace

bool encodeRoomAssemblyCooked2D(const RoomAssemblyConfig2D& config,
                                std::vector<std::uint8_t>& out,
                                std::string& error) {
    std::string json;
    if (!saveRoomAssemblyDocument2D(config, json, error)) return false;
    if (json.size() > kRoomAssemblyCooked2DMaxBytes
            - kRoomAssemblyCooked2DHeaderBytes) {
        error = "room recipe exceeds cooked size limit";
        return false;
    }
    std::vector<std::uint8_t> candidate;
    candidate.reserve(kRoomAssemblyCooked2DHeaderBytes + json.size());
    candidate.insert(candidate.end(), {'A', 'Y', 'R', 'M'});
    append32(candidate, 1);
    append32(candidate, static_cast<std::uint32_t>(json.size()));
    const auto payload = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(json.data()), json.size());
    append64(candidate, checksum(payload));
    candidate.insert(candidate.end(), payload.begin(), payload.end());
    out = std::move(candidate);
    error.clear();
    return true;
}

bool decodeRoomAssemblyCooked2D(std::span<const std::uint8_t> bytes,
                                RoomAssemblyConfig2D& out,
                                std::string& error) {
    if (bytes.size() < kRoomAssemblyCooked2DHeaderBytes
        || bytes.size() > kRoomAssemblyCooked2DMaxBytes
        || !std::equal(bytes.begin(), bytes.begin() + 4, "AYRM")
        || read32(bytes, 4) != 1) {
        error = "invalid room recipe envelope";
        return false;
    }
    const auto payloadSize = read32(bytes, 8);
    if (payloadSize != bytes.size() - kRoomAssemblyCooked2DHeaderBytes) {
        error = "room recipe byte count mismatch";
        return false;
    }
    const auto payload = bytes.subspan(kRoomAssemblyCooked2DHeaderBytes);
    if (checksum(payload) != read64(bytes, 12)) {
        error = "room recipe checksum mismatch";
        return false;
    }
    RoomAssemblyConfig2D parsed;
    const auto json = std::string(
        reinterpret_cast<const char*>(payload.data()), payload.size());
    if (!loadRoomAssemblyDocument2D(json, parsed, error)) return false;
    out = std::move(parsed);
    error.clear();
    return true;
}

} // namespace ayt::ay2d::editor
