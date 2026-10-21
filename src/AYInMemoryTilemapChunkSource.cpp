// AYInMemoryTilemapChunkSource.cpp — Phase 2 in-memory chunk source.
//
// design.md §6.2 + LRU eviction semantics. The class is a thin
// LRU cache + a request-id-to-coord pending map. AYResource already owns
// the .aytilemap loader, while this source remains an immediate in-memory
// source for CPU tools and tests. It is not a disk/network streaming source.
//
// Member-style helpers (`touch` / `putFront` / `eraseByKey` /
// `contains` / `find`) are class members rather than namespace-
// scope free functions so private storage (`_cache`, `_index`) stays
// encapsulated while still being reusable from the .cpp-side impl.

#include "AY2D/InMemoryTilemapChunkSource.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include "AYLog/Logger.h"

namespace ayt::ay2d {

namespace {

// Single handle allocator shared by resident and pending request paths.
// `_nextIndex` is the next index to issue. Index zero and generation zero
// stay reserved; after issuing kMaxIndex the allocator advances the
// generation and resets the next index to one (AH-8 / §13.37).
constexpr ChunkRequestHandle allocateRequestHandle(
    uint32_t& nextIndex,
    uint32_t& nextGeneration) noexcept {
    if (nextIndex == 0u || nextIndex > ChunkRequestHandle::kMaxIndex) {
        nextIndex = 1u;
    }
    if (nextGeneration == 0u) nextGeneration = 1u;

    const ChunkRequestHandle handle{nextIndex, nextGeneration};
    if (nextIndex == ChunkRequestHandle::kMaxIndex) {
        nextIndex = 1u;
        nextGeneration = (nextGeneration + 1u)
            & ChunkRequestHandle::kGenerationMask;
        if (nextGeneration == 0u) nextGeneration = 1u;
    } else {
        ++nextIndex;
    }
    return handle;
}

static_assert([]() constexpr {
    uint32_t index = ChunkRequestHandle::kMaxIndex;
    uint32_t generation = ChunkRequestHandle::kGenerationMask;
    const ChunkRequestHandle last = allocateRequestHandle(index, generation);
    const ChunkRequestHandle wrapped = allocateRequestHandle(index, generation);
    return last.isValid()
        && last.index() == ChunkRequestHandle::kMaxIndex
        && last.generation() == ChunkRequestHandle::kGenerationMask
        && wrapped.isValid()
        && wrapped.index() == 1u
        && wrapped.generation() == 1u;
}(), "request-handle wrap must skip reserved index/generation zero");

} // namespace

void InMemoryTilemapChunkSource::touch(MapKey key) noexcept {
    auto it = _index.find(key);
    if (it == _index.end()) return;
    // LRU touch: move the node to the back (MRU end). Splice-before-
    // end is the canonical idiom; the iterator stability means the
    // lookup map's stored iterator remains valid across the splice.
    if (it->second != std::prev(_cache.end())) {
        _cache.splice(_cache.end(), _cache, it->second);
    }
    _index[key] = it->second;
}

bool InMemoryTilemapChunkSource::putBack(ChunkCoord coord, ChunkData&& data) noexcept {
    // Phase 3 telemetry: read the byte count from `data` BEFORE the
    // move into the cache (post-move, `data` is in a moved-from state
    // and accessing its members is undefined behavior).
    const uint64_t bytes = (data.mode == TileIdPackMode::Narrow16)
        ? data.tileIds16.size() * sizeof(uint16_t)
        : data.tileIds32.size() * sizeof(uint32_t);
    try {
        _cache.emplace_back(coord, std::move(data));
    } catch (...) {
        return false;
    }
    const MapKey key = packKey(coord);
    try {
        if (!_index.emplace(key, std::prev(_cache.end())).second) {
            _cache.pop_back();
            return false;
        }
    } catch (...) {
        _cache.pop_back();
        return false;
    }
    _counters.chunk_io_bytes.fetch_add(bytes, std::memory_order_relaxed);
    _counters.chunk_resident_count.store(
        static_cast<uint32_t>(_cache.size()), std::memory_order_relaxed);
    return true;
}

void InMemoryTilemapChunkSource::eraseByKey(MapKey key) noexcept {
    auto it = _index.find(key);
    if (it == _index.end()) return;
    _cache.erase(it->second);
    _index.erase(it);
    _counters.chunk_resident_count.store(
        static_cast<uint32_t>(_cache.size()), std::memory_order_relaxed);
    // KI-3I-1 fix (§13.24): bump `evictions_lru` on per-key erase so
    // the per-key helper matches the bulk-path semantics
    // (`evictIfNeeded` / `evictDownTo` both bump). The bulk paths use
    // direct cache.erase() rather than going through this helper, so
    // the bump is not double-counted. The bump is `1u`, not the count
    // removed, because `eraseByKey` is per-key.
    _counters.evictions_lru.fetch_add(1u, std::memory_order_relaxed);
}

bool InMemoryTilemapChunkSource::contains(MapKey key) const noexcept {
    return _index.find(key) != _index.end();
}

InMemoryTilemapChunkSource::LRUList::iterator
InMemoryTilemapChunkSource::find(MapKey key) noexcept {
    auto it = _index.find(key);
    if (it == _index.end()) return _cache.end();
    return it->second;
}

bool InMemoryTilemapChunkSource::put(ChunkCoord coord, ChunkData data) noexcept {
    const MapKey key = packKey(coord);
    if (contains(key)) return false;  // pre-existing

    // Insert at MRU end (back), then evict from LRU end (front).
    if (!putBack(coord, std::move(data))) return false;
    evictIfNeeded();

    // Match any pending request for this coord. The pending map is
    // bookkeeping to keep request handles even when the source has
    // just delivered the chunk; clear matching entries so a future
    // `cancelChunk` is a clean no-op.
    //
    // Phase 3: the loop compares the packed (coord) key, not the
    // generation portion of the handle. Multiple outstanding
    // requests for the same coord share the same (coord) key, so
    // all of them get cleared at put() time (the matching has
    // already happened and the consumer is expected to consult
    // tryGetChunk next).
    //
    // Phase 3 telemetry: when a pending entry is matched, compute
    // the request → put latency and accumulate into
    // `chunk_io_us`. The latency is the wall-clock interval the
    // consumer waited for the chunk (lower is better; the budget
    // is 16 ms p99 per design.md §10.1).
    for (auto it = _pending.begin(); it != _pending.end(); ) {
        if (packKey(it->second.coord) == key) {
            const uint64_t nowUs = static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count());
            if (it->second.requestTimeUs != 0 && nowUs > it->second.requestTimeUs) {
                _counters.chunk_io_us.fetch_add(
                    nowUs - it->second.requestTimeUs, std::memory_order_relaxed);
            }
            it = _pending.erase(it);
        } else {
            ++it;
        }
    }
    return true;
}

bool InMemoryTilemapChunkSource::replaceChunk(
    ChunkCoord coord, ChunkData data) noexcept {
    static_assert(std::is_nothrow_move_assignable_v<ChunkData>);
    const MapKey key = packKey(coord);
    const auto resident = find(key);
    if (resident == _cache.end() || data.coord.x != coord.x
        || data.coord.y != coord.y || data.mode != resident->second.mode
        || resident->second.versionStamp
            == (std::numeric_limits<uint64_t>::max)()) {
        return false;
    }
    constexpr size_t kCells = 16u * 16u;
    const bool validPayload = data.mode == TileIdPackMode::Narrow16
        ? data.tileIds16.size() == kCells && data.tileIds32.empty()
        : data.mode == TileIdPackMode::Wide32
            && data.tileIds32.size() == kCells && data.tileIds16.empty();
    if (!validPayload) return false;

    const uint64_t bytes = data.populatedBytes();
    data.versionStamp = resident->second.versionStamp + 1u;
    resident->second = std::move(data);
    touch(key);
    _counters.chunk_io_bytes.fetch_add(bytes, std::memory_order_relaxed);
    return true;
}

void InMemoryTilemapChunkSource::evictIfNeeded() noexcept {
    if (_capacity == 0) return;
    // Drop from the front (least-recently-used).
    uint32_t evicted = 0;
    while (_cache.size() > _capacity) {
        const MapKey key = packKey(_cache.front().first);
        _cache.erase(_cache.begin());
        _index.erase(key);
        ++evicted;
    }
    // P3G.1 partial (§13.16): cumulative LRU eviction counter.
    // Bumped per evicted entry; same R-3G.2 discipline (resetAll
    // only). The gauge `chunk_resident_count` is refreshed as
    // before so a post-put() snapshot reflects the cached state.
    if (evicted > 0) {
        _counters.evictions_lru.fetch_add(evicted, std::memory_order_relaxed);
    }
    _counters.chunk_resident_count.store(
        static_cast<uint32_t>(_cache.size()), std::memory_order_relaxed);
}

ChunkRequestHandle InMemoryTilemapChunkSource::requestChunk(ChunkCoord coord) noexcept {
    const MapKey key = packKey(coord);
    uint64_t chargedBytes = 0u;

    // Already resident — synthesise a handle and touch it to MRU.
    if (contains(key)) {
        touch(key);
        return allocateRequestHandle(_nextRequestIndex, _nextRequestGen);
    }

    // Phase 3G (§18.2): rate gate. When `_maxIoBytesPerSec == 0`
    // the gate is disabled (R-3G.3a) and the rest of this
    // function falls through to the pre-P3G path. The gate
    // sits BEFORE the pending-map insert so a rejected request
    // does not accumulate `_pending` noise.
    if (_maxIoBytesPerSec != 0) {
        const uint64_t nowUs = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
        // Window rollover: when now - _windowStartUs exceeds the
        // 1-second window, reset the consumed counter and start a
        // new window.
        if (_windowStartUs == 0 || nowUs - _windowStartUs >= kRateWindowUs) {
            _windowStartUs    = nowUs;
            _consumedInWindow = 0;
        }
        // The chunk-bytes-per-request is the source's nominal —
        // all `InMemoryTilemapChunkSource` chunks use the same
        // width; we read it via the helper. P3G hard-codes the
        // 32 KB / 64 KB nominals.
        const uint64_t nominal = nominalChunkBytes(TileIdPackMode::Narrow16);
        if (_consumedInWindow + nominal > _maxIoBytesPerSec) {
            // Rate-limited: bump the rejection counter, return
            // an invalid handle. The caller's `tryGetChunk` will
            // see no entry and report "not loaded".
            _counters.chunk_io_reject.fetch_add(
                1u, std::memory_order_relaxed);
            return ChunkRequestHandle{0u, 0u};
        }
        _consumedInWindow += nominal;
        chargedBytes = nominal;
    }

    const ChunkRequestHandle handle = allocateRequestHandle(
        _nextRequestIndex, _nextRequestGen);
    const uint32_t id = handle.id();

    // Phase 3 telemetry: stamp the request time so put() can
    // compute the request → delivery latency into chunk_io_us.
    //
    // The wall clock read here is also used by the rate gate
    // above; we re-read here only for symmetry with the
    // pre-P3G path. The cost is one cheap `now()` call per
    // accepted request.
    const uint64_t nowUs = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    try {
        if (!_pending.emplace(id, PendingEntry{coord, nowUs}).second) {
            _consumedInWindow -= chargedBytes;
            return ChunkRequestHandle{};
        }
    } catch (...) {
        _consumedInWindow -= chargedBytes;
        return ChunkRequestHandle{};
    }
    return handle;
}

std::vector<ChunkRequestHandle>
InMemoryTilemapChunkSource::requestChunkRow(int32_t y,
                                            int32_t xStart,
                                            int32_t xEndExclusive) noexcept {
    // P3J.9 / §13.33: bulk-request a contiguous row of chunks.
    // The row is half-open `[xStart, xEndExclusive)`; empty rows
    // are an early return (no rate-gate charge, no pending insert).
    std::vector<ChunkRequestHandle> out;
    if (xEndExclusive <= xStart) return out;
    try {
        out.reserve(static_cast<size_t>(
            static_cast<int64_t>(xEndExclusive) - xStart));
    } catch (...) {
        return {};
    }

    for (int32_t x = xStart; x < xEndExclusive; ++x) {
        const ChunkCoord coord{x, y};
        const MapKey key  = packKey(coord);

        // P3J.9 dedup rule: if a request for this coord is already
        // pending, return the existing handle and skip both the
        // rate-gate charge and the pending-map insert. Multiple
        // outstanding handles for the same coord (one per
        // requestChunk call before any put lands) collapse to
        // the first one issued.
        ChunkRequestHandle existing{};
        bool found = false;
        for (const auto& kv : _pending) {
            if (packKey(kv.second.coord) == key) {
                existing = ChunkRequestHandle{kv.first};
                found = true;
                break;
            }
        }
        if (found) {
            out.push_back(existing);
            continue;
        }

        // No pending entry: delegate to `requestChunk` so the
        // rate-gate / pending / handle-allocation discipline
        // stays in one place (single source of truth).
        out.push_back(requestChunk(coord));
    }
    return out;
}

bool InMemoryTilemapChunkSource::tryGetChunk(ChunkCoord coord, ChunkData& out) noexcept {
    const MapKey key = packKey(coord);
    if (!contains(key)) return false;

    // Copy out — Phase 2 keeps the cached payload intact so the LRU
    // still works for the next caller. `move()` would empty the
    // shared source on subsequent calls.
    const auto it = find(key);
    ChunkData copy;
    try {
        copy = it->second;
    } catch (...) {
        return false;
    }
    out = std::move(copy);
    touch(key);
    return true;
}

bool InMemoryTilemapChunkSource::isResident(ChunkCoord coord) const noexcept {
    return contains(packKey(coord));
}

void InMemoryTilemapChunkSource::cancelChunk(ChunkRequestHandle handle) noexcept {
    if (!handle.isValid()) return;
    // Phase 3: erase by the full 32-bit id (index + generation
    // packed). The generation portion of the key ensures a stale
    // handle (e.g. an old chunk request that was already matched
    // and bumped) does not accidentally erase a fresh handle's
    // pending entry.
    _pending.erase(handle.id());
}

// ----------------------------------------------------------------------
// Phase 3G (design.md §18.1, §18.4): runtime budget mutators.
// ----------------------------------------------------------------------

void InMemoryTilemapChunkSource::setCapacity(uint32_t capacity) noexcept {
    // LRU wire: same `_capacity` field the ctor populates. Setting
    // to 0 disables the cap (unlimited, matches ctor default).
    _capacity = capacity;
    if (_capacity != 0) {
        // Drop anyone now over the cap (front = LRU). Uses the
        // same logic as `evictIfNeeded` but called explicitly so
        // the cap change takes effect without waiting on the next
        // `putBack`.
        uint32_t evicted = 0;
        while (_cache.size() > _capacity) {
            const MapKey k = packKey(_cache.front().first);
            _cache.erase(_cache.begin());
            _index.erase(k);
            ++evicted;
        }
        // P3G.1 partial: bump cumulative LRU eviction counter.
        if (evicted > 0) {
            _counters.evictions_lru.fetch_add(evicted, std::memory_order_relaxed);
        }
        _counters.chunk_resident_count.store(
            static_cast<uint32_t>(_cache.size()), std::memory_order_relaxed);
    }
    // Echo back into the budget request so `budget()` reads back
    // the same number.
    _budgetRequest.maxChunksLoaded = _capacity;
}

void InMemoryTilemapChunkSource::setMaxChunksCpuSoftCap(uint32_t softCap) noexcept {
    // P3G.2a (§13.15): in-AY2D CPU soft cap. `0` = disabled.
    // Non-zero AND below `_capacity` triggers immediate
    // `evictDownTo(softCap)`. Non-zero AND >= `_capacity` is a
    // no-op (the hard cap rules). The `setBudget` aggregator
    // calls this same path on the budget's `maxChunksCpuSoftCap`
    // field.
    _maxChunksCpuSoftCap = softCap;
    _budgetRequest.maxChunksCpuSoftCap = softCap;
    if (softCap != 0 && _capacity != 0 && softCap < _capacity) {
        evictDownTo(softCap);
    }
    // softCap >= _capacity case: hard cap rules; soft cap is a
    // no-op. softCap == 0 case: disabled; nothing to trim.
}

void InMemoryTilemapChunkSource::evictDownTo(uint32_t target) noexcept {
    // P3G.2a (§13.15): trim the cache down to `target` by
    // evicting LRU-front entries. No-op when already below
    // `target`. The pin-set (Phase 4 streaming) is the future
    // home of "blocked eviction" tracking; today no pins
    // exist so `chunk_io_residency_reject` stays at 0 in the
    // trim path.
    //
    // P3I.2 / §13.21 amendment: `target == 0` is interpreted as
    // "drain everything" regardless of `_capacity`. The
    // pre-P3I.2 sentinel-of-one behaviour would leave one chunk
    // behind whenever `purgeChunks` (the only caller that uses
    // `target == 0` today) tried to drain; the resulting
    // `evictions_lru` would under-count by 1, breaking the
    // §13.21 L-3I-4 invariant that one purge equals one bump
    // per previously-resident chunk. P3G.2a callers reach this
    // function with `softCap > 0`, so the sentinel path is
    // preserved for the non-purge case.
    const uint32_t sentinelTarget = target;  // 0 means "drain everything"
    uint32_t evicted = 0;
    while (_cache.size() > sentinelTarget) {
        const MapKey k = packKey(_cache.front().first);
        _cache.erase(_cache.begin());
        _index.erase(k);
        ++evicted;
    }
    // P3G.1 partial: bump cumulative LRU eviction counter
    // (soft-cap trim is still an LRU eviction in P3G.2a).
    if (evicted > 0) {
        _counters.evictions_lru.fetch_add(evicted, std::memory_order_relaxed);
    }
    _counters.chunk_resident_count.store(
        static_cast<uint32_t>(_cache.size()), std::memory_order_relaxed);
}

void InMemoryTilemapChunkSource::cancelAllPending() noexcept {
    // P3I.2 / §13.21 L-3I-4: clear the pending-request map. No
    // counter bump. The pending requests never occupied an LRU
    // slot, so cancelling them is not an eviction — they were
    // never resident. Idempotent (clearing an empty map is a
    // no-op).
    _pending.clear();
}

void InMemoryTilemapChunkSource::purgeChunks() noexcept {
    // P3I.2 / §13.21: drop every resident chunk + cancel every
    // pending load. Called by `World2D::removeTilemap` when the
    // owning tilemap goes away.
    //
    // Step 1: cancel pending requests (no eviction counter bump;
    // L-3I-4). Step 2: drain the cache via `evictDownTo(0)`.
    // `evictDownTo(0)` with `_capacity == 0` (the unlimited
    // ctor default) drains fully per its sentinel logic, so we
    // do NOT need a separate `clear()` shortcut here — going
    // through `evictDownTo` keeps the bgfx-leak guard green
    // (L-3I-3) and bumps `evictions_lru` exactly once per
    // resident chunk.
    //
    // Idempotent: a second consecutive call sees an empty cache
    // and an empty pending map and is a no-op.
    cancelAllPending();
    evictDownTo(0);
}

void InMemoryTilemapChunkSource::setMaxIoBytesPerSec(uint64_t bytesPerSec) noexcept {
    // R-3G.3a: 0 disables the gate. The `_windowStartUs` is
    // intentionally NOT reset here — if the gate is re-enabled
    // later, the new window starts on the next `requestChunk`
    // call (lazy).
    _maxIoBytesPerSec = bytesPerSec;
    _budgetRequest.maxIoBytesPerSec = bytesPerSec;
}

bool InMemoryTilemapChunkSource::setBudget(const TilemapBudget& b) noexcept {
    // R-3G.4: policy == LRU is the only one wired. Distance /
    // TimeWindow return false (no-op; R-3G.1).
    if (b.eviction != EvictionPolicy::LRU) {
        // P3G.1 partial (§13.16): log a warning so the caller
        // can diagnose a non-functional budget shape. The
        // Distance / TimeWindow policies need a camera
        // reference (Distance) and per-entry access timestamps
        // (TimeWindow); neither is in InMemoryTilemapChunkSource
        // today. The cross-module Phase 4 streaming PR
        // (§4.2.1) owns the real implementation. Counters
        // `evictions_distance` / `evictions_time_window` are
        // scaffolding (always 0) and stay at 0 across this
        // warning path.
        const char* policyName =
            (b.eviction == EvictionPolicy::Distance)   ? "Distance"   :
            (b.eviction == EvictionPolicy::TimeWindow) ? "TimeWindow" : "Unknown";
        ayt::log::warn(
            "[AY2D::InMemoryTilemapChunkSource::setBudget] non-LRU policy '%s' requested; "
            "full wiring deferred to cross-module Phase 4 streaming PR per R-3G.1 (camera + timestamp). "
            "Returning false; previous budget remains in effect.",
            policyName);
        return false;
    }

    setCapacity(b.maxChunksLoaded);
    setMaxIoBytesPerSec(b.maxIoBytesPerSec);
    // P3G.2a: soft cap is the in-AY2D second-layer CPU cap.
    // Routes through `setMaxChunksCpuSoftCap` so the trim
    // logic is in one place.
    setMaxChunksCpuSoftCap(b.maxChunksCpuSoftCap);
    // Residency side: acknowledged but not wired (R-3G.4).
    _budgetRequest.maxChunksResident = b.maxChunksResident;
    return true;
}

void InMemoryTilemapChunkSource::advanceWindowForTest(uint64_t nowUs) noexcept {
    // R-3G.7: test-only deterministic helper. Bumps the
    // window's `_windowStartUs` such that the next
    // `requestChunk` call rolls the window forward — so the
    // caller does not need a real-time `sleep`.
    //
    // Setting `_windowStartUs` to a value older than the window
    // triggers the rollover branch in `requestChunk`. The new
    // window then starts at `nowUs` (the actual wall clock
    // read inside `requestChunk`).
    if (_maxIoBytesPerSec != 0 && _windowStartUs != 0) {
        _windowStartUs = nowUs - kRateWindowUs - 1u;
    }
}

} // namespace ayt::ay2d
