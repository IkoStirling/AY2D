#include "AY2D/TileMixtureHeatCheckpoint2D.h"

#include <new>
#include <type_traits>
#include <utility>

namespace ayt::ay2d {
namespace {
using Status = TileMixtureHeatCheckpointStatus2D;
constexpr std::size_t kHeader = 16;
constexpr std::size_t kTail = 8;
constexpr std::size_t kMaxBytes = 68u * 1024u * 1024u;
static_assert(std::is_nothrow_swappable_v<MixtureFacilityLayout2D>);

void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    for (unsigned i = 0; i < 2; ++i) out.push_back(std::uint8_t(value >> (8 * i)));
}
void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) out.push_back(std::uint8_t(value >> (8 * i)));
}
void put64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) out.push_back(std::uint8_t(value >> (8 * i)));
}
std::uint64_t hashBytes(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    for (auto byte : bytes) hash = (hash ^ byte) * 1099511628211ull;
    return hash;
}
struct Reader {
    std::span<const std::uint8_t> bytes;
    std::size_t pos = 0;
    bool get(unsigned width, std::uint64_t& value) noexcept {
        if (width > bytes.size() - pos) return false;
        value = 0;
        for (unsigned i = 0; i < width; ++i)
            value |= std::uint64_t(bytes[pos++]) << (8 * i);
        return true;
    }
};
Status mapOverlay(TileOverlayCheckpointStatus2D status) noexcept {
    switch (status) {
    case TileOverlayCheckpointStatus2D::Ok: return Status::Ok;
    case TileOverlayCheckpointStatus2D::InvalidState: return Status::InvalidState;
    case TileOverlayCheckpointStatus2D::InvalidBytes: return Status::InvalidBytes;
    case TileOverlayCheckpointStatus2D::UnsupportedVersion: return Status::UnsupportedVersion;
    case TileOverlayCheckpointStatus2D::BaseMismatch: return Status::BaseMismatch;
    case TileOverlayCheckpointStatus2D::Capacity: return Status::Capacity;
    case TileOverlayCheckpointStatus2D::TileConflict: return Status::TileConflict;
    }
    return Status::InvalidState;
}
Status mapHeat(MixtureFacilityCheckpointStatus2D status) noexcept {
    switch (status) {
    case MixtureFacilityCheckpointStatus2D::None: return Status::Ok;
    case MixtureFacilityCheckpointStatus2D::InvalidState: return Status::InvalidState;
    case MixtureFacilityCheckpointStatus2D::InvalidBytes: return Status::InvalidBytes;
    case MixtureFacilityCheckpointStatus2D::UnsupportedVersion: return Status::UnsupportedVersion;
    case MixtureFacilityCheckpointStatus2D::Capacity: return Status::Capacity;
    }
    return Status::InvalidState;
}
} // namespace

TileMixtureHeatCheckpointStatus2D encodeTileMixtureHeatCheckpoint2D(
    const Tilemap& authored, const Tilemap& live,
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    const MixtureFacilityLayout2D& layout,
    const MixtureFacilityHeatLedger2D& heatLedger,
    std::vector<std::uint8_t>& out) noexcept {
    if (live.cols != matter.cols() || live.rows != matter.rows())
        return Status::InvalidState;
    try {
        std::vector<std::uint8_t> overlay, heat;
        const auto overlayStatus = encodeTileOverlayCheckpoint2D(
            authored, live, overlay);
        if (overlayStatus != TileOverlayCheckpointStatus2D::Ok)
            return mapOverlay(overlayStatus);
        const auto heatStatus = encodeMixtureFacilityHeatCheckpoint2D(
            matter, facility, layout, heatLedger, heat);
        if (heatStatus != MixtureFacilityCheckpointStatus2D::None)
            return mapHeat(heatStatus);
        const auto total = kHeader + overlay.size() + heat.size() + kTail;
        if (total > kMaxBytes) return Status::Capacity;
        std::vector<std::uint8_t> candidate;
        candidate.reserve(total);
        candidate.insert(candidate.end(), {'A', 'Y', 'T', 'H'});
        put16(candidate, 1); put16(candidate, 0);
        put32(candidate, std::uint32_t(overlay.size()));
        put32(candidate, std::uint32_t(heat.size()));
        candidate.insert(candidate.end(), overlay.begin(), overlay.end());
        candidate.insert(candidate.end(), heat.begin(), heat.end());
        put64(candidate, hashBytes(candidate));
        out.swap(candidate);
        return Status::Ok;
    } catch (const std::bad_alloc&) { return Status::Capacity; }
}

TileMixtureHeatCheckpointStatus2D restoreTileMixtureHeatCheckpoint2D(
    std::span<const std::uint8_t> bytes, const Tilemap& authored,
    TileEditJournal2D& journal, MatterMixture2D& matter,
    FacilityNetwork2D& facility, MixtureFacilityLayout2D& layout,
    MixtureFacilityHeatLedger2D& heatLedger) noexcept {
    if (bytes.size() < kHeader + kTail || bytes.size() > kMaxBytes)
        return Status::InvalidBytes;
    Reader reader{bytes};
    std::uint64_t value;
    for (auto expected : {'A', 'Y', 'T', 'H'})
        if (!reader.get(1, value) || value != std::uint8_t(expected))
            return Status::InvalidBytes;
    if (!reader.get(2, value)) return Status::InvalidBytes;
    if (value != 1) return Status::UnsupportedVersion;
    if (!reader.get(2, value) || value) return Status::InvalidBytes;
    std::uint64_t overlaySize, heatSize;
    if (!reader.get(4, overlaySize) || !reader.get(4, heatSize) ||
        overlaySize < 36 || heatSize < 32 ||
        kHeader + overlaySize + heatSize + kTail != bytes.size())
        return Status::InvalidBytes;
    Reader tail{bytes.last(kTail)};
    if (!tail.get(8, value) ||
        value != hashBytes(bytes.first(bytes.size() - kTail)))
        return Status::InvalidBytes;
    try {
        MatterMixture2D stagedMatter;
        FacilityNetwork2D stagedFacility;
        MixtureFacilityLayout2D stagedLayout;
        MixtureFacilityHeatLedger2D stagedHeat;
        const auto heatStatus = restoreMixtureFacilityHeatCheckpoint2D(
            bytes.subspan(kHeader + std::size_t(overlaySize),
                std::size_t(heatSize)), stagedMatter, stagedFacility,
                stagedLayout, stagedHeat);
        if (heatStatus != MixtureFacilityCheckpointStatus2D::None)
            return mapHeat(heatStatus);
        if (journal.cols() != stagedMatter.cols() ||
            journal.rows() != stagedMatter.rows())
            return Status::InvalidState;
        const auto overlayStatus = restoreTileOverlayCheckpoint2D(
            bytes.subspan(kHeader, std::size_t(overlaySize)),
            authored, journal);
        if (overlayStatus != TileOverlayCheckpointStatus2D::Ok)
            return mapOverlay(overlayStatus);
        // No allocations or callbacks after the tile batch commits.
        matter.swapState(stagedMatter);
        facility.swapState(stagedFacility);
        using std::swap;
        swap(layout, stagedLayout);
        heatLedger.tick = stagedHeat.tick;
        heatLedger.entries.swap(stagedHeat.entries);
        return Status::Ok;
    } catch (const std::bad_alloc&) { return Status::Capacity; }
}

} // namespace ayt::ay2d
