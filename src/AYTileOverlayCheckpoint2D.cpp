#include "AY2D/TileOverlayCheckpoint2D.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <new>
#include <utility>

namespace ayt::ay2d {
namespace {
constexpr std::size_t kHeader = 28;
constexpr std::size_t kEntry = 8;
constexpr std::size_t kTail = 8;
constexpr std::uint64_t kOffset = 14695981039346656037ull;
constexpr std::uint64_t kPrime = 1099511628211ull;
using Status = TileOverlayCheckpointStatus2D;

void mix8(std::uint64_t& hash, std::uint8_t value) noexcept {
    hash = (hash ^ value) * kPrime;
}
void mix32(std::uint64_t& hash, std::uint32_t value) noexcept {
    for (unsigned i = 0; i < 4; ++i) mix8(hash, std::uint8_t(value >> (8 * i)));
}
std::uint64_t hashBytes(std::span<const std::uint8_t> bytes) noexcept {
    auto hash = kOffset;
    for (auto byte : bytes) mix8(hash, byte);
    return hash;
}
void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    for (unsigned i = 0; i < 2; ++i) out.push_back(std::uint8_t(value >> (8 * i)));
}
void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) out.push_back(std::uint8_t(value >> (8 * i)));
}
void put64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) out.push_back(std::uint8_t(value >> (8 * i)));
}
struct Reader {
    std::span<const std::uint8_t> bytes;
    std::size_t pos = 0;
    bool get(unsigned width, std::uint64_t& result) noexcept {
        if (width > bytes.size() - pos) return false;
        result = 0;
        for (unsigned i = 0; i < width; ++i)
            result |= std::uint64_t(bytes[pos++]) << (8 * i);
        return true;
    }
};
bool validMap(const Tilemap& map) noexcept {
    const auto count = map.tileCount();
    if (!map.cols || !map.rows || count > 16ull * 1024 * 1024 ||
        map.cols > std::uint32_t(std::numeric_limits<std::int32_t>::max()) ||
        map.rows > std::uint32_t(std::numeric_limits<std::int32_t>::max()) ||
        !map.tileWidth || !map.tileHeight ||
        !std::isfinite(map.cellOrigin.x) || !std::isfinite(map.cellOrigin.y))
        return false;
    if (map.mode == TileIdPackMode::Narrow16)
        return map.defaultTileId <= 0xffffu && map.tileIds32.empty() &&
            (map.tileIds16.empty() || map.tileIds16.size() == count);
    if (map.mode == TileIdPackMode::Wide32)
        return map.tileIds16.empty() &&
            (map.tileIds32.empty() || map.tileIds32.size() == count);
    return false;
}
bool sameMetadata(const Tilemap& a, const Tilemap& b) noexcept {
    return a.cols == b.cols && a.rows == b.rows &&
        a.tileWidth == b.tileWidth && a.tileHeight == b.tileHeight &&
        a.defaultTileId == b.defaultTileId && a.mode == b.mode &&
        std::bit_cast<std::uint32_t>(a.cellOrigin.x) ==
            std::bit_cast<std::uint32_t>(b.cellOrigin.x) &&
        std::bit_cast<std::uint32_t>(a.cellOrigin.y) ==
            std::bit_cast<std::uint32_t>(b.cellOrigin.y) &&
        a.tileCollisionFlags == b.tileCollisionFlags;
}
std::uint64_t baseSignature(const Tilemap& map) {
    auto hash = kOffset;
    mix32(hash, map.cols); mix32(hash, map.rows);
    mix32(hash, map.tileWidth); mix32(hash, map.tileHeight);
    mix32(hash, map.defaultTileId); mix32(hash, std::uint32_t(map.mode));
    mix32(hash, std::bit_cast<std::uint32_t>(map.cellOrigin.x));
    mix32(hash, std::bit_cast<std::uint32_t>(map.cellOrigin.y));
    std::vector<std::pair<std::uint32_t, CollisionFlags>> flags(
        map.tileCollisionFlags.begin(), map.tileCollisionFlags.end());
    std::sort(flags.begin(), flags.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    mix32(hash, std::uint32_t(flags.size()));
    for (const auto& [id, value] : flags) {
        mix32(hash, id); mix32(hash, std::uint32_t(value));
    }
    for (std::uint32_t row = 0; row < map.rows; ++row)
        for (std::uint32_t col = 0; col < map.cols; ++col)
            mix32(hash, map.getTile(TileCoord{std::int32_t(col), std::int32_t(row)}));
    return hash;
}
} // namespace

TileOverlayCheckpointStatus2D encodeTileOverlayCheckpoint2D(
    const Tilemap& authored, const Tilemap& current,
    std::vector<std::uint8_t>& out) noexcept {
    if (!validMap(authored) || !validMap(current) ||
        !sameMetadata(authored, current)) return Status::InvalidState;
    try {
        std::vector<std::pair<std::uint32_t, std::uint32_t>> changes;
        changes.reserve(64);
        for (std::uint32_t row = 0; row < authored.rows; ++row) {
            for (std::uint32_t col = 0; col < authored.cols; ++col) {
                const TileCoord cell{std::int32_t(col), std::int32_t(row)};
                if (authored.getTile(cell) == current.getTile(cell)) continue;
                if (changes.size() == TileEditJournal2D::kMaxEdits)
                    return Status::Capacity;
                changes.emplace_back(row * authored.cols + col,
                    current.getTile(cell));
            }
        }
        std::vector<std::uint8_t> candidate;
        candidate.reserve(kHeader + changes.size() * kEntry + kTail);
        candidate.insert(candidate.end(), {'A', 'Y', 'T', 'O'});
        put16(candidate, 1); put16(candidate, 0);
        put32(candidate, authored.cols); put32(candidate, authored.rows);
        put64(candidate, baseSignature(authored));
        put32(candidate, std::uint32_t(changes.size()));
        for (const auto& [index, tile] : changes) {
            put32(candidate, index); put32(candidate, tile);
        }
        put64(candidate, hashBytes(candidate));
        out.swap(candidate);
        return Status::Ok;
    } catch (const std::bad_alloc&) { return Status::Capacity; }
}

TileOverlayCheckpointStatus2D restoreTileOverlayCheckpoint2D(
    std::span<const std::uint8_t> bytes, const Tilemap& authored,
    TileEditJournal2D& journal) noexcept {
    if (bytes.size() < kHeader + kTail ||
        bytes.size() > kHeader + TileEditJournal2D::kMaxEdits * kEntry + kTail)
        return Status::InvalidBytes;
    Reader reader{bytes};
    std::uint64_t value = 0;
    for (auto expected : {'A', 'Y', 'T', 'O'})
        if (!reader.get(1, value) || value != std::uint8_t(expected))
            return Status::InvalidBytes;
    if (!reader.get(2, value)) return Status::InvalidBytes;
    if (value != 1) return Status::UnsupportedVersion;
    if (!reader.get(2, value) || value) return Status::InvalidBytes;
    std::uint64_t cols, rows, signature, count;
    if (!reader.get(4, cols) || !reader.get(4, rows) ||
        !reader.get(8, signature) || !reader.get(4, count) ||
        count > TileEditJournal2D::kMaxEdits ||
        bytes.size() != kHeader + count * kEntry + kTail)
        return Status::InvalidBytes;
    Reader tail{bytes.last(kTail)};
    if (!tail.get(8, value) || value != hashBytes(bytes.first(bytes.size() - kTail)))
        return Status::InvalidBytes;
    const auto& target = journal.tilemap();
    if (&authored == &target || !validMap(authored) || !validMap(target) ||
        !sameMetadata(authored, target) || cols != authored.cols ||
        rows != authored.rows ||
        journal.token().generation == std::numeric_limits<std::uint64_t>::max())
        return Status::InvalidState;
    try {
        if (signature != baseSignature(authored) ||
            signature != baseSignature(target)) return Status::BaseMismatch;
        const auto token = journal.token();
        if (journal.apply(token, {}) != TileEditStatus2D::Ok)
            return Status::TileConflict;
        std::vector<TileEdit2D> edits;
        edits.reserve(std::size_t(count));
        std::uint64_t previous = std::numeric_limits<std::uint64_t>::max();
        for (std::uint64_t i = 0; i < count; ++i) {
            std::uint64_t index, replacement;
            if (!reader.get(4, index) || !reader.get(4, replacement) ||
                index >= authored.tileCount() ||
                (i && index <= previous) ||
                (authored.mode == TileIdPackMode::Narrow16 && replacement > 0xffffu))
                return Status::InvalidBytes;
            const TileCoord cell{std::int32_t(index % authored.cols),
                std::int32_t(index / authored.cols)};
            const auto expected = authored.getTile(cell);
            if (expected == replacement) return Status::InvalidBytes;
            edits.push_back({cell, expected, std::uint32_t(replacement)});
            previous = index;
        }
        const auto applied = journal.apply(token, edits);
        if (applied != TileEditStatus2D::Ok)
            return applied == TileEditStatus2D::Capacity
                ? Status::Capacity : Status::TileConflict;
        // Generation cannot overflow: checked before the single edit batch.
        (void)journal.resetBaseline();
        return Status::Ok;
    } catch (const std::bad_alloc&) { return Status::Capacity; }
}

} // namespace ayt::ay2d
