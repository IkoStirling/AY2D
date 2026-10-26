#include "AY2D/MixtureSnapshotCodec2D.h"

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <new>

namespace ayt::ay2d {
namespace {
constexpr std::array<std::uint8_t, 4> kMagic{'A', 'Y', 'M', '2'};
constexpr std::uint16_t kVersion = 1;
constexpr std::size_t kHeaderBytes = 4 + 2 + 2 + 4 * 7 + 8 + 4 + 4;
constexpr std::size_t kMaximumBytes = 64u * 1024u * 1024u;
constexpr MixtureCell2D kEmpty{};

void write8(std::vector<std::uint8_t>& out, std::uint8_t value) {
    out.push_back(value);
}
void write16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    for (unsigned i = 0; i < 2; ++i) write8(out, static_cast<std::uint8_t>(value >> (8 * i)));
}
void write32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) write8(out, static_cast<std::uint8_t>(value >> (8 * i)));
}
void write64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) write8(out, static_cast<std::uint8_t>(value >> (8 * i)));
}
std::uint64_t checksum(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    for (auto byte : bytes) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}
void writeCell(std::vector<std::uint8_t>& out, const MixtureCell2D& cell) {
    for (auto value : cell.gas) write32(out, value);
    for (auto value : cell.liquid) write32(out, value);
    write64(out, std::bit_cast<std::uint64_t>(cell.heat));
    write32(out, cell.heatCapacity);
    write8(out, cell.solid ? 1u : 0u);
}
struct Reader {
    std::span<const std::uint8_t> bytes;
    std::size_t pos = 0;
    bool read8(std::uint8_t& value) noexcept {
        if (pos >= bytes.size()) return false;
        value = bytes[pos++]; return true;
    }
    bool read16(std::uint16_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 2; ++i) {
            std::uint8_t byte;
            if (!read8(byte)) return false;
            value |= std::uint16_t(byte) << (8 * i);
        }
        return true;
    }
    bool read32(std::uint32_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 4; ++i) {
            std::uint8_t byte;
            if (!read8(byte)) return false;
            value |= std::uint32_t(byte) << (8 * i);
        }
        return true;
    }
    bool read64(std::uint64_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 8; ++i) {
            std::uint8_t byte;
            if (!read8(byte)) return false;
            value |= std::uint64_t(byte) << (8 * i);
        }
        return true;
    }
};
bool readCell(Reader& reader, MixtureCell2D& cell) noexcept {
    for (auto& value : cell.gas) if (!reader.read32(value)) return false;
    for (auto& value : cell.liquid) if (!reader.read32(value)) return false;
    std::uint64_t heat;
    std::uint8_t solid;
    if (!reader.read64(heat) || !reader.read32(cell.heatCapacity) ||
        !reader.read8(solid) || solid > 1) return false;
    cell.heat = std::bit_cast<std::int64_t>(heat);
    cell.solid = solid == 1;
    return true;
}
}

MixtureSnapshotCodecStatus2D encodeMixtureSnapshot2D(
    const MixtureSnapshot2D& snapshot, std::vector<std::uint8_t>& out) noexcept {
    MatterMixture2D probe;
    const auto validated = probe.restore(snapshot);
    if (validated == MatterError2D::Capacity)
        return MixtureSnapshotCodecStatus2D::Capacity;
    if (validated != MatterError2D::None)
        return MixtureSnapshotCodecStatus2D::InvalidSnapshot;
    try {
        std::vector<std::uint8_t> candidate;
        const auto worst = kHeaderBytes + snapshot.cells.size() * 50u + 8u;
        if (worst > kMaximumBytes) return MixtureSnapshotCodecStatus2D::Capacity;
        candidate.reserve(std::min(worst, std::size_t{1u << 20}));
        candidate.insert(candidate.end(), kMagic.begin(), kMagic.end());
        write16(candidate, kVersion);
        write16(candidate, 0);
        write32(candidate, snapshot.cols);
        write32(candidate, snapshot.rows);
        write32(candidate, snapshot.speciesCount);
        for (auto id : snapshot.speciesIds) write32(candidate, id);
        write64(candidate, snapshot.tick);
        write32(candidate, static_cast<std::uint32_t>(snapshot.cells.size()));
        const auto runCountOffset = candidate.size();
        write32(candidate, 0);
        std::uint32_t runCount = 0;
        for (std::size_t begin = 0; begin < snapshot.cells.size();) {
            const bool empty = snapshot.cells[begin] == kEmpty;
            auto end = begin + 1;
            while (end < snapshot.cells.size() &&
                   (snapshot.cells[end] == kEmpty) == empty) ++end;
            write32(candidate, static_cast<std::uint32_t>(end - begin));
            write8(candidate, empty ? 0u : 1u);
            if (!empty)
                for (auto i = begin; i < end; ++i) writeCell(candidate, snapshot.cells[i]);
            ++runCount;
            begin = end;
        }
        for (unsigned i = 0; i < 4; ++i)
            candidate[runCountOffset + i] = static_cast<std::uint8_t>(runCount >> (8 * i));
        write64(candidate, checksum(candidate));
        if (candidate.size() > kMaximumBytes)
            return MixtureSnapshotCodecStatus2D::Capacity;
        out.swap(candidate);
        return MixtureSnapshotCodecStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureSnapshotCodecStatus2D::Capacity;
    }
}

MixtureSnapshotCodecStatus2D decodeMixtureSnapshot2D(
    std::span<const std::uint8_t> bytes, MixtureSnapshot2D& out) noexcept {
    if (bytes.size() < kHeaderBytes + 8 || bytes.size() > kMaximumBytes)
        return MixtureSnapshotCodecStatus2D::InvalidBytes;
    Reader trailer{bytes.last(8)};
    std::uint64_t expectedHash;
    if (!trailer.read64(expectedHash) ||
        expectedHash != checksum(bytes.first(bytes.size() - 8)))
        return MixtureSnapshotCodecStatus2D::InvalidBytes;
    Reader reader{bytes};
    for (auto expected : kMagic) {
        std::uint8_t actual;
        if (!reader.read8(actual) || actual != expected)
            return MixtureSnapshotCodecStatus2D::InvalidBytes;
    }
    std::uint16_t version, reserved;
    if (!reader.read16(version) || !reader.read16(reserved))
        return MixtureSnapshotCodecStatus2D::InvalidBytes;
    if (version != kVersion) return MixtureSnapshotCodecStatus2D::UnsupportedVersion;
    if (reserved) return MixtureSnapshotCodecStatus2D::InvalidBytes;
    MixtureSnapshot2D candidate;
    candidate.schema = 1;
    std::uint32_t cellCount, runCount;
    if (!reader.read32(candidate.cols) || !reader.read32(candidate.rows) ||
        !reader.read32(candidate.speciesCount))
        return MixtureSnapshotCodecStatus2D::InvalidBytes;
    for (auto& id : candidate.speciesIds)
        if (!reader.read32(id)) return MixtureSnapshotCodecStatus2D::InvalidBytes;
    if (!reader.read64(candidate.tick) || !reader.read32(cellCount) ||
        !reader.read32(runCount) || !candidate.cols || !candidate.rows ||
        candidate.cols > MatterGrid2D::kMaxDimension ||
        candidate.rows > MatterGrid2D::kMaxDimension ||
        cellCount != static_cast<std::uint64_t>(candidate.cols) * candidate.rows ||
        !runCount || runCount > cellCount)
        return MixtureSnapshotCodecStatus2D::InvalidBytes;
    try {
        candidate.cells.reserve(cellCount);
        std::uint8_t lastKind = 2;
        for (std::uint32_t run = 0; run < runCount; ++run) {
            std::uint32_t length;
            std::uint8_t kind;
            if (!reader.read32(length) || !reader.read8(kind) || !length ||
                kind > 1 || kind == lastKind ||
                length > cellCount - candidate.cells.size())
                return MixtureSnapshotCodecStatus2D::InvalidBytes;
            lastKind = kind;
            if (kind == 0) {
                candidate.cells.insert(candidate.cells.end(), length, kEmpty);
            } else {
                for (std::uint32_t i = 0; i < length; ++i) {
                    MixtureCell2D cell;
                    if (!readCell(reader, cell) || cell == kEmpty)
                        return MixtureSnapshotCodecStatus2D::InvalidBytes;
                    candidate.cells.push_back(cell);
                }
            }
        }
        std::uint64_t storedHash;
        if (candidate.cells.size() != cellCount || !reader.read64(storedHash) ||
            reader.pos != bytes.size() || storedHash != expectedHash)
            return MixtureSnapshotCodecStatus2D::InvalidBytes;
        MatterMixture2D probe;
        const auto validated = probe.restore(candidate);
        if (validated == MatterError2D::Capacity)
            return MixtureSnapshotCodecStatus2D::Capacity;
        if (validated != MatterError2D::None)
            return MixtureSnapshotCodecStatus2D::InvalidSnapshot;
        out = std::move(candidate);
        return MixtureSnapshotCodecStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureSnapshotCodecStatus2D::Capacity;
    }
}
} // namespace ayt::ay2d
