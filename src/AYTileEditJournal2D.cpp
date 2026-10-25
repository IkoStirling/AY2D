#include "AY2D/TileEditJournal2D.h"

#include <algorithm>
#include <atomic>
#include <limits>
#include <new>

namespace ayt::ay2d {
namespace {
bool lessChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool sameChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
} // namespace

TileEditJournal2D::TileEditJournal2D(Tilemap& tilemap) noexcept
    : _tilemap(&tilemap) { captureBaseline(); }

void TileEditJournal2D::captureBaseline() noexcept {
    _observedMutations = _tilemap->counters.tiles_mutated.load(
        std::memory_order_relaxed);
    _cols = _tilemap->cols;
    _rows = _tilemap->rows;
    _defaultTileId = _tilemap->defaultTileId;
    _mode = _tilemap->mode;
}

bool TileEditJournal2D::unchangedOutsideJournal() const noexcept {
    return _tilemap->counters.tiles_mutated.load(std::memory_order_relaxed)
            == _observedMutations
        && _tilemap->cols == _cols && _tilemap->rows == _rows
        && _tilemap->defaultTileId == _defaultTileId
        && _tilemap->mode == _mode;
}

TileEditStatus2D TileEditJournal2D::apply(TileEditToken2D expected,
    const std::vector<TileEdit2D>& edits) noexcept {
    if (!unchangedOutsideJournal()) return TileEditStatus2D::ExternalMutation;
    if (expected != token()) return TileEditStatus2D::Conflict;
    if (edits.size() > kMaxEdits) return TileEditStatus2D::Capacity;
    if (edits.empty()) return TileEditStatus2D::Ok;
    const auto count = static_cast<std::uint64_t>(_cols) * _rows;
    if (!_cols || !_rows || count > 16ull * 1024 * 1024
        || _cols > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())
        || _rows > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())
        || (_mode != TileIdPackMode::Narrow16 && _mode != TileIdPackMode::Wide32)
        || (_mode == TileIdPackMode::Narrow16 && _defaultTileId > 0xffffu))
        return TileEditStatus2D::Invalid;
    const auto size = static_cast<std::size_t>(count);
    const bool firstWrite = _mode == TileIdPackMode::Narrow16
        ? _tilemap->tileIds16.empty() : _tilemap->tileIds32.empty();
    if ((_mode == TileIdPackMode::Narrow16
            && (!_tilemap->tileIds32.empty()
                || (!firstWrite && _tilemap->tileIds16.size() != size)))
        || (_mode == TileIdPackMode::Wide32
            && (!_tilemap->tileIds16.empty()
                || (!firstWrite && _tilemap->tileIds32.size() != size))))
        return TileEditStatus2D::ExternalMutation;
    if (_revision == std::numeric_limits<std::uint64_t>::max())
        return TileEditStatus2D::Capacity;
    try {
        std::vector<std::uint64_t> positions;
        std::vector<ChunkCoord> chunks;
        positions.reserve(edits.size());
        chunks.reserve(edits.size());
        for (const auto& edit : edits) {
            if (!_tilemap->isInRange(edit.cell)
                || (_mode == TileIdPackMode::Narrow16
                    && (edit.expected > 0xffffu || edit.replacement > 0xffffu)))
                return TileEditStatus2D::Invalid;
            const auto cellIndex = static_cast<std::uint64_t>(edit.cell.y) * _cols
                + static_cast<std::uint32_t>(edit.cell.x);
            positions.push_back(cellIndex);
            if (_tilemap->getTile(edit.cell) != edit.expected)
                return TileEditStatus2D::Conflict;
            if (edit.expected != edit.replacement)
                chunks.push_back({edit.cell.x / static_cast<std::int32_t>(kChunkWidth),
                    edit.cell.y / static_cast<std::int32_t>(kChunkWidth)});
        }
        std::sort(positions.begin(), positions.end());
        if (std::adjacent_find(positions.begin(), positions.end()) != positions.end())
            return TileEditStatus2D::Invalid;
        if (chunks.empty()) return TileEditStatus2D::Ok;
        std::sort(chunks.begin(), chunks.end(), lessChunk);
        chunks.erase(std::unique(chunks.begin(), chunks.end(), sameChunk),
            chunks.end());

        std::vector<std::uint16_t> pending16;
        std::vector<std::uint32_t> pending32;
        if (firstWrite) {
            if (_mode == TileIdPackMode::Narrow16)
                pending16.assign(size, static_cast<std::uint16_t>(_defaultTileId));
            else pending32.assign(size, _defaultTileId);
        }
        // No allocation or user callback occurs after this point.
        if (firstWrite) {
            if (_mode == TileIdPackMode::Narrow16)
                _tilemap->tileIds16.swap(pending16);
            else _tilemap->tileIds32.swap(pending32);
            _tilemap->counters.tiles_resident.store(size, std::memory_order_relaxed);
        }
        for (const auto& edit : edits) {
            if (edit.expected == edit.replacement) continue;
            const auto cellIndex = static_cast<std::size_t>(edit.cell.y) * _cols
                + static_cast<std::uint32_t>(edit.cell.x);
            if (_mode == TileIdPackMode::Narrow16)
                _tilemap->tileIds16[cellIndex]
                    = static_cast<std::uint16_t>(edit.replacement);
            else _tilemap->tileIds32[cellIndex] = edit.replacement;
        }
        const auto index = (_head + _count) % kHistoryRevisions;
        _history[index].chunks.swap(chunks);
        _history[index].revision = ++_revision;
        if (_count < kHistoryRevisions) ++_count;
        else _head = (_head + 1) % kHistoryRevisions;
        _tilemap->counters.tiles_mutated.fetch_add(1u,
            std::memory_order_relaxed);
        captureBaseline();
        return TileEditStatus2D::Ok;
    } catch (const std::bad_alloc&) {
        return TileEditStatus2D::Capacity;
    }
}

TileEditChanges2D TileEditJournal2D::changesSince(TileEditToken2D since) const {
    TileEditChanges2D result;
    result.current = token();
    if (!unchangedOutsideJournal()) {
        result.status = TileEditStatus2D::ExternalMutation;
        return result;
    }
    if (since.generation != _generation
        || since.revision > _revision
        || (_count && since.revision < _history[_head].revision - 1)) {
        result.status = TileEditStatus2D::FullRefresh;
        return result;
    }
    for (std::size_t i = 0; i < _count; ++i) {
        const auto& batch = _history[(_head + i) % kHistoryRevisions];
        if (batch.revision > since.revision)
            result.chunks.insert(result.chunks.end(),
                batch.chunks.begin(), batch.chunks.end());
    }
    std::sort(result.chunks.begin(), result.chunks.end(), lessChunk);
    result.chunks.erase(std::unique(result.chunks.begin(), result.chunks.end(),
        sameChunk), result.chunks.end());
    return result;
}

bool TileEditJournal2D::resetBaseline() noexcept {
    if (_generation == std::numeric_limits<std::uint64_t>::max()) return false;
    ++_generation;
    _revision = 0;
    _head = _count = 0;
    captureBaseline();
    return true;
}

} // namespace ayt::ay2d
