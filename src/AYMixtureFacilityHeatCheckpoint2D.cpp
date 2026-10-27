#include "AY2D/MixtureFacilityHeatCheckpoint2D.h"

#include <bit>
#include <new>
#include <utility>

namespace ayt::ay2d {
namespace {
constexpr std::size_t kHeaderBytes = 24;
constexpr std::size_t kEntryBytes = 16;
constexpr std::size_t kMaxBytes = 67u * 1024u * 1024u;
void put8(std::vector<std::uint8_t>& out, std::uint8_t value) {
    out.push_back(value);
}
void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    for (unsigned i = 0; i < 2; ++i) put8(out, std::uint8_t(value >> (8 * i)));
}
void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) put8(out, std::uint8_t(value >> (8 * i)));
}
void put64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) put8(out, std::uint8_t(value >> (8 * i)));
}
std::uint64_t hashBytes(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t value = 14695981039346656037ull;
    for (const auto byte : bytes) { value ^= byte; value *= 1099511628211ull; }
    return value;
}
struct Cursor {
    std::span<const std::uint8_t> bytes;
    std::size_t position = 0;
    bool get8(std::uint8_t& value) noexcept {
        if (position >= bytes.size()) return false;
        value = bytes[position++];
        return true;
    }
    bool get16(std::uint16_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 2; ++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value |= std::uint16_t(byte) << (8 * i);
        }
        return true;
    }
    bool get32(std::uint32_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 4; ++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value |= std::uint32_t(byte) << (8 * i);
        }
        return true;
    }
    bool get64(std::uint64_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 8; ++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value |= std::uint64_t(byte) << (8 * i);
        }
        return true;
    }
};
}

MixtureFacilityCheckpointStatus2D encodeMixtureFacilityHeatCheckpoint2D(
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    const MixtureFacilityLayout2D& layout,
    const MixtureFacilityHeatLedger2D& heatLedger,
    std::vector<std::uint8_t>& out) noexcept {
    if (layout.directed || matter.tick() != facility.tick() ||
        !validateMixtureFacilityHeatLedger2D(facility, heatLedger))
        return MixtureFacilityCheckpointStatus2D::InvalidState;
    try {
        std::vector<std::uint8_t> inner;
        const auto status = encodeMixtureFacilityLayoutCheckpoint2D(
            matter, facility, layout, inner);
        if (status != MixtureFacilityCheckpointStatus2D::None) return status;
        const auto total = kHeaderBytes + inner.size() +
            heatLedger.entries.size() * kEntryBytes + 8;
        if (total > kMaxBytes)
            return MixtureFacilityCheckpointStatus2D::Capacity;
        std::vector<std::uint8_t> candidate;
        candidate.reserve(total);
        for (const auto character : {'A', 'Y', 'M', 'H'})
            put8(candidate, std::uint8_t(character));
        put16(candidate, 1);
        put16(candidate, 0);
        put32(candidate, std::uint32_t(inner.size()));
        put32(candidate, std::uint32_t(heatLedger.entries.size()));
        put64(candidate, heatLedger.tick);
        candidate.insert(candidate.end(), inner.begin(), inner.end());
        for (const auto& entry : heatLedger.entries) {
            put64(candidate, entry.nodeId);
            put64(candidate, std::bit_cast<std::uint64_t>(entry.heat));
        }
        put64(candidate, hashBytes(candidate));
        out.swap(candidate);
        return MixtureFacilityCheckpointStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureFacilityCheckpointStatus2D::Capacity;
    }
}

MixtureFacilityCheckpointStatus2D restoreMixtureFacilityHeatCheckpoint2D(
    std::span<const std::uint8_t> bytes, MatterMixture2D& matter,
    FacilityNetwork2D& facility, MixtureFacilityLayout2D& layout,
    MixtureFacilityHeatLedger2D& heatLedger) noexcept {
    if (bytes.size() < kHeaderBytes + 8 || bytes.size() > kMaxBytes)
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    Cursor tail{bytes.last(8)};
    std::uint64_t expectedHash;
    if (!tail.get64(expectedHash) ||
        expectedHash != hashBytes(bytes.first(bytes.size() - 8)))
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    Cursor cursor{bytes};
    for (const auto expected : {'A', 'Y', 'M', 'H'}) {
        std::uint8_t actual;
        if (!cursor.get8(actual) || actual != expected)
            return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    }
    std::uint16_t version, flags;
    std::uint32_t innerSize, entryCount;
    std::uint64_t tick;
    if (!cursor.get16(version) || !cursor.get16(flags) ||
        !cursor.get32(innerSize) || !cursor.get32(entryCount) ||
        !cursor.get64(tick))
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    if (version != 1)
        return MixtureFacilityCheckpointStatus2D::UnsupportedVersion;
    if (flags || entryCount > FacilityNetwork2D::kMaxNodes ||
        innerSize > bytes.size() - kHeaderBytes - 8 ||
        kHeaderBytes + std::size_t(innerSize) +
            std::size_t(entryCount) * kEntryBytes + 8 != bytes.size())
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    try {
        MatterMixture2D stagedMatter;
        FacilityNetwork2D stagedFacility;
        MixtureFacilityLayout2D stagedLayout;
        const auto restored = restoreMixtureFacilityLayoutCheckpoint2D(
            bytes.subspan(kHeaderBytes, innerSize), stagedMatter,
            stagedFacility, stagedLayout);
        if (restored != MixtureFacilityCheckpointStatus2D::None)
            return restored;
        MixtureFacilityHeatLedger2D stagedHeat;
        stagedHeat.tick = tick;
        stagedHeat.entries.reserve(entryCount);
        cursor.position = kHeaderBytes + innerSize;
        for (std::uint32_t i = 0; i < entryCount; ++i) {
            std::uint64_t nodeId, heatBits;
            if (!cursor.get64(nodeId) || !cursor.get64(heatBits))
                return MixtureFacilityCheckpointStatus2D::InvalidBytes;
            stagedHeat.entries.push_back({nodeId,
                std::bit_cast<std::int64_t>(heatBits)});
        }
        if (cursor.position != bytes.size() - 8 || stagedLayout.directed ||
            stagedMatter.tick() != tick ||
            !validateMixtureFacilityHeatLedger2D(stagedFacility, stagedHeat))
            return MixtureFacilityCheckpointStatus2D::InvalidState;
        matter.swapState(stagedMatter);
        facility.swapState(stagedFacility);
        using std::swap;
        swap(layout, stagedLayout);
        heatLedger.tick = tick;
        heatLedger.entries.swap(stagedHeat.entries);
        return MixtureFacilityCheckpointStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureFacilityCheckpointStatus2D::Capacity;
    }
}

} // namespace ayt::ay2d
