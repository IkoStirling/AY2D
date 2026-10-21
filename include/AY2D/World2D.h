#pragma once
// AY2D/World2D.h — CPU tilemap registry for standalone tools and tests.
//
// `World2D` tracks handles, layer order, a resource epoch, optional borrowed
// chunk sources and telemetry. It does not own a rendered Scene or load
// `.aytilemap` resources; production Scene composition uses AYEntity's
// TilemapComponent path. Historical Phase 3 plans live in design.md.
// Multiple instances can coexist and each has a process-local snapshot ID.
// Callers own each world and every chunk source borrowed by its entries.

#include <cstdint>
#include <utility>
#include <vector>

#include "AY2D/2DCounters.h"

namespace ayt::ay2d {

struct TilemapHandle {
    uint32_t    id = 0;       // 0 = invalid; monotonic
    uint32_t    generation = 0;  // bumped on remove / swap (ABA safety)

    [[nodiscard]] constexpr bool operator==(const TilemapHandle& o) const noexcept {
        return id == o.id && generation == o.generation;
    }
    [[nodiscard]] constexpr bool operator!=(const TilemapHandle& o) const noexcept {
        return !(*this == o);
    }
};

// P3H.2 + P3H.3 (§13.14 / §13.19): read-only view of one
// `World2D::Entry`. The struct lives in this header (not in
// `AY2D/World2DSnapshot.h`) so both `World2D::foreachTilemapView`
// (header-inline template, P3H.3) and `World2DSnapshot` (P3H.2)
// can include it without a circular dependency.
//
// No `resource` field by design: registration initializes that borrowed
// pointer to null, and the view exposes only stable ordering metadata.
struct TilemapEntryView {
    TilemapHandle handle     {};       // default = invalid (id=0, gen=0)
    uint32_t      layer      = 0;      // 0..31
    uint32_t      sortingKey = 0;      // 0..0x00FFFFFF
};

struct [[deprecated("TilemapBinding is dead code; use TilemapEntryView via World2DSnapshot")]] TilemapBinding {
    TilemapHandle handle;
    uint32_t      layer = 0;     // 0..31
    uint32_t      sortingKey = 0;  // 0..0xFFFFFF
};

// Forward-declared to keep AY2D/World2D.h free of AYResource includes.
class IAYTilemap;

// P3I.2 / §13.21: forward-declared so `Entry::chunkSource` can be
// a non-owning pointer. The chunk-source binding lives in the
// World2D-side metadata (this struct), NOT in `Tilemap` itself,
// because today `World2D::Entry` is the only registry that
// carries per-tilemap identity (`IAYTilemap* resource` is the
// future loader hook). The `Tilemap` struct (AY2D/Tilemap.h) holds
// only the tile-id array + animation table; it has no
// `chunkSource` accessor. Cross-module PR to AYResource will
// own the resource-side binding; this declaration only describes
// where AY2D stores the chunk source pointer today.
class ITilemapChunkSource;

struct World2D {
    World2D() noexcept;

    // Bumped on successful add, remove and swap operations. Public for
    // historical compatibility; callers should read through the accessor.
    uint64_t resourceEpoch = 0;

    // Tilemap registry. Each entry is a (handle, layer, sortingKey)
    // tuple plus a non-owning resource pointer. Registration sets that
    // pointer to null. This CPU registry uses a vector and linear lookup.
    struct Entry {
        TilemapHandle          handle;
        uint32_t               layer = 0;
        uint32_t               sortingKey = 0;
        IAYTilemap*            resource    = nullptr;  // borrowed; not populated by addTilemap
        // P3I.2 / §13.21 + §18.4: non-owning chunk source pointer.
        // nullptr means either "no chunk source bound" (legacy
        // 2-arg addTilemap) or "future multi-tilemap shared source"
        // (Phase 4 streaming, §18.4 future hook). When removeTilemap
        // finds this non-null, it calls purgeChunks() BEFORE
        // erasing the entry (L-3I-5 ordering lock).
        ITilemapChunkSource*   chunkSource = nullptr;
    };

    std::vector<Entry> entries;

    // Telemetry counters (design.md §10.1.1). Owned by the
    // world; consumers mirror the AYPhysics pattern (see
    // AYPhysics/PhysicsManager.h:77-79).
    Ay2DCounters counters;

    // -----------------------------------------------------------------------
    // Mutation API (all bump `resourceEpoch`).
    // -----------------------------------------------------------------------

    // Add a tilemap at `layer / sortingKey`. Returns the assigned
    // handle. Allocation failure or exhausted 32-bit handle space returns an
    // invalid handle without changing the registry, epoch or counters. The
    // resource pointer is initialized to null.
    [[nodiscard]] TilemapHandle addTilemap(uint32_t layer,
                                           uint32_t sortingKey) noexcept;

    // P3I.2 / §13.21: 3-arg overload that also binds a chunk
    // source. The 2-arg overload above is preserved (and now
    // delegates here with `nullptr`), so existing callers / tests
    // are not touched. The chunk source pointer is non-owning;
    // the caller (typically a system / Scene loader) is
    // responsible for keeping the source alive for as long as the
    // entry exists. `removeTilemap` will call `purgeChunks()` on
    // the bound source (L-3I-5) before erasing the entry.
    [[nodiscard]] TilemapHandle addTilemap(uint32_t layer,
                                           uint32_t sortingKey,
                                           ITilemapChunkSource* chunkSource) noexcept;

    // Remove a tilemap by handle. Returns true iff `handle` matched
    // an entry; false if the handle is invalid or the generation
    // bits don't match (basic ABA guard).
    bool removeTilemap(TilemapHandle handle) noexcept;

    // Change a tilemap's (layer, sortingKey) in one call. The registry is
    // not synchronized for concurrent mutation. Same return contract as
    // removeTilemap.
    bool swapTilemap(TilemapHandle handle,
                     uint32_t newLayer,
                     uint32_t newSortingKey) noexcept;

    // Look up the tilemap binding by handle. Returns nullptr if not
    // found.
    [[nodiscard]] const Entry* find(TilemapHandle handle) const noexcept;
    [[nodiscard]]       Entry* find(TilemapHandle handle)       noexcept;

    // -----------------------------------------------------------------------
    // Read-only API.
    // -----------------------------------------------------------------------

    // Counter accessor (Section §3.4 lock — bumps only on the
    // specific events listed above).
    [[nodiscard]] uint64_t resourceEpochValue() const noexcept {
        return resourceEpoch;
    }

    // Stable process-local identity for snapshot comparison. Distinct worlds
    // may have equal epochs and equal tilemap handles.
    [[nodiscard]] uint64_t instanceId() const noexcept { return _instanceId; }

    [[nodiscard]] uint32_t size() const noexcept {
        return static_cast<uint32_t>(entries.size());
    }

    // P3H.3 (§13.19): read-only visitor over the registry.
    // Returns `TilemapEntryView` (handle / layer / sortingKey)
    // per entry — never hands out the raw `Entry&` or its borrowed
    // resource/chunk-source pointers. Header-inline so the
    // call site can pick the visitor type; the visitor
    // signature is `void(const TilemapEntryView&)`. The
    // visitor is const, so it cannot mutate the registry;
    // resourceEpoch is also not bumped (read-only path; §3.4
    // lock). Order = `entries` order = registration order
    // (the same order `World2DSnapshot::build()` uses).
    //
    // P3H.2 `World2DSnapshot::build` is the eager-snapshot
    // counterpart; `foreachTilemapView` is the lazy streaming
    // counterpart (no copy; the visitor processes entries as
    // they are emitted).
    template <typename F>
    void foreachTilemapView(F f) const {
        for (const auto& e : entries) {
            f(TilemapEntryView{e.handle, e.layer, e.sortingKey});
        }
    }

    // Layer + sortingKey -> sort key (design.md §7.4):
    // `(layer << 24) | (sortingKey & 0x00FFFFFF)`.
    [[nodiscard]] static constexpr uint32_t packSortKey(uint32_t layer,
                                                        uint32_t sortingKey) noexcept {
        return ((layer & 0x1Fu) << 24) | (sortingKey & 0x00FFFFFFu);
    }

private:
    uint64_t _instanceId = 0;
    uint32_t _nextTilemapId = 1;            // 0 = invalid
    uint32_t _nextTilemapGeneration = 1;    // monotonic, ABA-safe

    void bumpEpoch() noexcept { ++resourceEpoch; }
    // Remove the entry whose handle matches exactly. Returns the
    // iterator + a bool signaling whether anything was removed.
    bool removeEntryByHandle(TilemapHandle handle);

    // P3I.2 / §13.21: find the entry by exact handle match (id +
    // generation). Used by `removeTilemap` to read `chunkSource`
    // BEFORE the entry is erased (L-3I-5: purge must happen while
    // the entry is still alive). Returns nullptr when not found
    // or when the handle has been invalidated by a prior
    // remove/swap (generation bits don't match).
    [[nodiscard]] Entry* findEntryByHandle(TilemapHandle handle) noexcept;
};

} // namespace ayt::ay2d
