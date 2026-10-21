// AYWorld2D.cpp — standalone CPU tilemap registry.
//
// Successful add/remove/swap operations bump the resource epoch. Entries use
// linear lookup and borrow any bound chunk source; registration does not
// load resources or create a rendered Scene. Production Scene ownership is
// handled by AYEntity's TilemapComponent path.

#include "AY2D/World2D.h"
#include "AY2D/TilemapChunkSource.h"  // P3I.2: need the full type to call purgeChunks()

#include <algorithm>
#include <atomic>
#include <new>
#include <stdexcept>

namespace ayt::ay2d {

namespace {
std::atomic<uint64_t> nextWorldId{1u};
}

World2D::World2D() noexcept
    : _instanceId(nextWorldId.fetch_add(1u, std::memory_order_relaxed)) {}

TilemapHandle World2D::addTilemap(uint32_t layer, uint32_t sortingKey) noexcept {
    // Legacy 2-arg overload: delegate with `nullptr`. The 3-arg
    // overload below is the canonical add path (P3I.2 / §13.21).
    return addTilemap(layer, sortingKey, nullptr);
}

TilemapHandle World2D::addTilemap(uint32_t layer,
                                  uint32_t sortingKey,
                                  ITilemapChunkSource* chunkSource) noexcept {
    if (_nextTilemapId == 0u || _nextTilemapGeneration == 0u) return {};
    Entry e;
    e.handle.id         = _nextTilemapId;
    // Each successful add receives a new local id and generation. Neither
    // counter advances when vector growth fails.
    e.handle.generation = _nextTilemapGeneration;
    e.layer             = layer;
    e.sortingKey        = sortingKey;
    e.resource          = nullptr;
    // P3I.2 / §13.21: bind the chunk source pointer (non-owning).
    // `nullptr` means "no source bound" — the entry is still
    // valid; `removeTilemap` just skips the purge step in that
    // case.
    e.chunkSource       = chunkSource;
    try {
        entries.push_back(std::move(e));
    } catch (const std::bad_alloc&) {
        return {};
    } catch (const std::length_error&) {
        return {};
    }
    ++_nextTilemapId;
    ++_nextTilemapGeneration;
    bumpEpoch();
    // Phase 3C (§14.2): in-world gauge bump on successful add.
    counters.tilemaps_in_world.fetch_add(1u, std::memory_order_relaxed);
    return entries.back().handle;
}

bool World2D::removeEntryByHandle(TilemapHandle handle) {
    if (!handle.id) return false;
    auto it = std::find_if(entries.begin(), entries.end(),
        [&](const Entry& e) {
            return e.handle.id == handle.id
                && e.handle.generation == handle.generation;
        });
    if (it == entries.end()) return false;
    // The entry disappears after erase; future registrations mint fresh ids.
    // Preserve the historical generation bump before erase, though no
    // tombstone is retained and fresh registrations do not reuse the id.
    it->handle.generation = handle.generation + 1;
    entries.erase(it);
    return true;
}

bool World2D::removeTilemap(TilemapHandle handle) noexcept {
    // P3I.2 / §13.21 L-3I-5 strict ordering:
    //   1. find the entry pointer (entry still alive)
    //   2. if it has a bound chunk source, call purgeChunks()
    //      BEFORE erasing the entry
    //   3. erase via removeEntryByHandle (which also bumps the
    //      generation so any stale handle fails ABA check)
    //   4. bumpEpoch (resourceEpoch is bumped only by the
    //      remove, not by the purge — purge is internal to
    //      removeTilemap; §3.4 lock)
    //   5. saturating decrement tilemaps_in_world
    //
    // The previous (pre-P3I.2) body did just (3)+(4)+(5); chunk
    // eviction did not happen at all. The new ordering preserves
    // (3)+(4)+(5) verbatim and adds (1)+(2).
    Entry* e = findEntryByHandle(handle);
    if (!e) return false;
    if (e->chunkSource) e->chunkSource->purgeChunks();
    if (removeEntryByHandle(handle)) {
        bumpEpoch();
        // Phase 3C (§14.2): decrement gauge with saturating guard
        // (R-3C.1). On a fresh world or after an unmatched add (which
        // never bumps), saturate to 0 instead of underflowing the
        // uint32_t.
        const uint32_t prev = counters.tilemaps_in_world.load(std::memory_order_relaxed);
        if (prev > 0u) {
            counters.tilemaps_in_world.store(prev - 1u, std::memory_order_relaxed);
        }
        return true;
    }
    return false;
}

bool World2D::swapTilemap(TilemapHandle handle,
                          uint32_t newLayer,
                          uint32_t newSortingKey) noexcept {
    if (!handle.id) return false;
    auto it = std::find_if(entries.begin(), entries.end(),
        [&](const Entry& e) {
            return e.handle.id == handle.id
                && e.handle.generation == handle.generation;
        });
    if (it == entries.end()) return false;
    it->layer      = newLayer;
    it->sortingKey = newSortingKey;
    bumpEpoch();
    // Phase 3C (§14.2): swap is in-place — no count delta (only
    // resourceEpoch bumps, per the §3.4 lock).
    return true;
}

const World2D::Entry* World2D::find(TilemapHandle handle) const noexcept {
    if (!handle.id) return nullptr;
    auto it = std::find_if(entries.cbegin(), entries.cend(),
        [&](const Entry& e) {
            return e.handle.id == handle.id
                && e.handle.generation == handle.generation;
        });
    return it == entries.cend() ? nullptr : &(*it);
}

World2D::Entry* World2D::findEntryByHandle(TilemapHandle handle) noexcept {
    // P3I.2 / §13.21: non-const, mutable-pointer variant used by
    // `removeTilemap` to read `chunkSource` BEFORE erasing the
    // entry. Mirrors the lookup logic in `find()` / `removeEntryByHandle`
    // (exact id + generation match).
    if (!handle.id) return nullptr;
    auto it = std::find_if(entries.begin(), entries.end(),
        [&](const Entry& e) {
            return e.handle.id == handle.id
                && e.handle.generation == handle.generation;
        });
    return it == entries.end() ? nullptr : &(*it);
}

World2D::Entry* World2D::find(TilemapHandle handle) noexcept {
    if (!handle.id) return nullptr;
    auto it = std::find_if(entries.begin(), entries.end(),
        [&](const Entry& e) {
            return e.handle.id == handle.id
                && e.handle.generation == handle.generation;
        });
    return it == entries.end() ? nullptr : &(*it);
}

} // namespace ayt::ay2d
