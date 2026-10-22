#include <AY2D/World2D.h>
#include <AY2D/World2DSnapshot.h>
#include <AY2D/TilemapCollisionAdapter.h>
#include <AY2DEditor/TilemapDocument.h>
#include <AY2D/SpriteCulling.h>
#include <AY2D/Tilemap.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {
// Count a successful build first: Debug STL may allocate an iterator proxy
// before the vector storage, while Release STL may not.
std::atomic<int> allocationsBeforeFailure{-1};
std::atomic<bool> countAllocations{false};
std::atomic<int> observedAllocations{0};
}

void* operator new(std::size_t size)
{
    if (countAllocations.load()) observedAllocations.fetch_add(1);
    const int remaining = allocationsBeforeFailure.load();
    if (remaining >= 0
        && allocationsBeforeFailure.fetch_sub(1) == 0) {
        allocationsBeforeFailure.store(-1);
        throw std::bad_alloc{};
    }
    if (void* memory = std::malloc(size)) return memory;
    throw std::bad_alloc{};
}

void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }

int main()
{
    ayt::ay2d::World2D world;
    allocationsBeforeFailure.store(0);
    const ayt::ay2d::TilemapHandle rejected = world.addTilemap(1u, 2u);
    if (rejected.id != 0u || world.size() != 0u
        || world.resourceEpochValue() != 0u
        || world.counters.tilemaps_in_world.load() != 0u) {
        std::puts("Failed add changed World2D state");
        return 1;
    }
    const ayt::ay2d::TilemapHandle accepted = world.addTilemap(1u, 2u);
    if (accepted.id != 1u || accepted.generation != 1u
        || world.resourceEpochValue() != 1u || world.size() != 1u) {
        std::puts("Failed add consumed a handle or blocked retry");
        return 2;
    }

    observedAllocations.store(0);
    countAllocations.store(true);
    const auto probe = ayt::ay2d::World2DSnapshot::build(world);
    countAllocations.store(false);
    if (probe.entries.size() != 1u || observedAllocations.load() < 1) {
        std::puts("Could not identify snapshot storage allocation");
        return 3;
    }
    allocationsBeforeFailure.store(observedAllocations.load() - 1);
    bool propagated = false;
    try {
        (void)ayt::ay2d::World2DSnapshot::build(world);
    } catch (const std::bad_alloc&) {
        propagated = true;
    }
    if (!propagated || world.size() != 1u
        || world.resourceEpochValue() != 1u) {
        std::puts("Snapshot allocation failure did not propagate cleanly");
        return 4;
    }
    const auto snapshot = ayt::ay2d::World2DSnapshot::build(world);
    if (snapshot.entries.size() != 1u
        || snapshot.entries[0].handle != accepted) {
        std::puts("Snapshot retry failed");
        return 5;
    }
    ayt::ay2d::Tilemap map;
    map.cols = map.rows = 2u;
    map.tileWidth = map.tileHeight = 16u;
    map.setTile(ayt::ay2d::TileCoord{1, 0}, 7u);
    map.tileCollisionFlags[7u] = ayt::ay2d::CollisionFlags::Solid;
    ayt::ay2d::TilemapCollisionQueryAdapter query(map);
    std::vector<ayt::ay2d::TileSweepHit2D> contacts;
    allocationsBeforeFailure.store(0);
    if (query.sweepAabbAll({0.0f, 0.0f}, {8.0f, 8.0f},
            {8.0f, 0.0f}, contacts) || !contacts.empty()) {
        std::puts("Sweep allocation failure leaked partial contacts");
        return 6;
    }
    if (!query.sweepAabbAll({0.0f, 0.0f}, {8.0f, 8.0f},
            {8.0f, 0.0f}, contacts) || contacts.size() != 1u) {
        std::puts("Sweep allocation failure blocked retry");
        return 7;
    }
    ayt::ay2d::Ray2D ray;
    ray.origin = {8.0f, 8.0f};
    ray.direction = {1.0f, 0.0f};
    map.setTile(ayt::ay2d::TileCoord{0, 0}, 7u);
    std::vector<ayt::ay2d::RaycastHit2D> rayHits;
    // Let the first result allocate, then reject growth for the second hit.
    allocationsBeforeFailure.store(1);
    if (query.raycastAll(ray, 8.0f, rayHits) || !rayHits.empty()) {
        std::puts("Ray allocation failure leaked partial hits");
        return 8;
    }
    if (!query.raycastAll(ray, 8.0f, rayHits) || rayHits.size() != 2u) {
        std::puts("Ray allocation failure blocked retry");
        return 9;
    }
    ayt::ay2d::editor::TilemapDocument editorMap;
    if (!editorMap.create(64u, 64u, 16u, 16u, 0u)) return 10;
    observedAllocations.store(0);
    countAllocations.store(true);
    const uint32_t probeCount = editorMap.floodFill(0u, 0u, 1u);
    countAllocations.store(false);
    const int fillAllocations = observedAllocations.load();
    if (probeCount != 4096u || fillAllocations < 4) {
        std::puts("Could not identify region-growth allocation");
        return 11;
    }
    if (!editorMap.create(64u, 64u, 16u, 16u, 0u)) return 12;
    allocationsBeforeFailure.store(fillAllocations / 2);
    if (editorMap.floodFill(0u, 0u, 1u) != 0u) {
        std::puts("Failed fill reported a partial region");
        return 13;
    }
    for (uint32_t row = 0u; row < 64u; ++row) {
        for (uint32_t col = 0u; col < 64u; ++col) {
            if (editorMap.tileAt(col, row) != 0u) {
                std::puts("Failed fill changed a tile before region collection");
                return 14;
            }
        }
    }
    if (editorMap.floodFill(0u, 0u, 1u) != 4096u) {
        std::puts("Failed fill blocked retry");
        return 15;
    }
    ayt::ay2d::Sprite sprite;
    sprite.worldMatrix = ayt::math::Float3x3::identity();
    std::vector<ayt::ay2d::Sprite> sprites{sprite};
    ayt::ay2d::OrthographicCamera camera;
    camera.viewSize = 10.0f;
    camera.viewport.widthPx = 800;
    camera.viewport.heightPx = 800;
    std::vector<ayt::ay2d::SpriteDrawCmd> draws(1u);
    allocationsBeforeFailure.store(0);
    bool spriteAllocationPropagated = false;
    try {
        ayt::ay2d::buildSpriteScene(sprites, camera, draws);
    } catch (const std::bad_alloc&) {
        spriteAllocationPropagated = true;
    }
    if (!spriteAllocationPropagated || !draws.empty()) {
        std::puts("Sprite scene allocation failure did not clear output");
        return 16;
    }
    ayt::ay2d::buildSpriteScene(sprites, camera, draws);
    if (draws.size() != 1u) {
        std::puts("Sprite scene retry failed");
        return 17;
    }
    std::vector<ayt::ay2d::SpriteDrawCmd> emptyDraws;
    allocationsBeforeFailure.store(1);
    bool outputAllocationPropagated = false;
    try {
        ayt::ay2d::buildSpriteScene(sprites, camera, emptyDraws);
    } catch (const std::bad_alloc&) {
        outputAllocationPropagated = true;
    }
    if (!outputAllocationPropagated || !emptyDraws.empty()) {
        std::puts("Sprite output allocation failure exposed partial draws");
        return 18;
    }
    ayt::ay2d::buildSpriteScene(sprites, camera, emptyDraws);
    if (emptyDraws.size() != 1u) {
        std::puts("Sprite output allocation retry failed");
        return 19;
    }
    ayt::ay2d::Tilemap single;
    single.cols = single.rows = 4u;
    single.defaultTileId = 2u;
    allocationsBeforeFailure.store(0);
    single.setTile(ayt::ay2d::TileCoord{1, 1}, 7u);
    if (!single.tileIds16.empty() || single.getTile(ayt::ay2d::TileCoord{1, 1}) != 2u
        || single.counters.tiles_resident.load() != 0u
        || single.counters.tiles_mutated.load() != 0u) {
        std::puts("Single tile allocation failure changed the map");
        return 20;
    }
    single.setTile(ayt::ay2d::TileCoord{1, 1}, 7u);
    if (single.getTile(ayt::ay2d::TileCoord{1, 1}) != 7u
        || single.getTile(ayt::ay2d::TileCoord{0, 0}) != 2u) {
        std::puts("Single tile allocation retry failed");
        return 21;
    }

    ayt::ay2d::Tilemap ranged;
    ranged.cols = ranged.rows = 4u;
    ranged.defaultTileId = 3u;
    const ayt::ay2d::TileRect area{1, 1, 3, 3};
    allocationsBeforeFailure.store(0);
    if (ayt::ay2d::setTileRange(ranged, area, 9u)
        || !ranged.tileIds16.empty()
        || ranged.counters.tiles_mutated.load() != 0u) {
        std::puts("Range allocation failure changed the map");
        return 22;
    }
    if (!ayt::ay2d::setTileRange(ranged, area, 9u)
        || ranged.getTile(ayt::ay2d::TileCoord{1, 1}) != 9u
        || ranged.getTile(ayt::ay2d::TileCoord{0, 0}) != 3u) {
        std::puts("Range allocation retry failed");
        return 23;
    }

    ayt::ay2d::Tilemap copySource;
    copySource.cols = copySource.rows = 4u;
    copySource.mode = ayt::ay2d::TileIdPackMode::Wide32;
    copySource.setTile(ayt::ay2d::TileCoord{0, 0}, 100000u);
    ayt::ay2d::Tilemap copyDestination;
    copyDestination.cols = copyDestination.rows = 4u;
    copyDestination.mode = ayt::ay2d::TileIdPackMode::Wide32;
    allocationsBeforeFailure.store(0);
    if (ayt::ay2d::copyTileRange(copyDestination,
            {1, 1, 2, 2}, copySource, {0, 0})
        || !copyDestination.tileIds32.empty()
        || copyDestination.counters.tiles_mutated.load() != 0u) {
        std::puts("Copy allocation failure changed the destination");
        return 24;
    }
    if (!ayt::ay2d::copyTileRange(copyDestination,
            {1, 1, 2, 2}, copySource, {0, 0})
        || copyDestination.getTile(ayt::ay2d::TileCoord{1, 1}) != 100000u) {
        std::puts("Copy allocation retry failed");
        return 25;
    }
    ayt::ay2d::Tilemap animated;
    animated.animationTable.resize(1u);
    animated.animationTable[0].push_back({42u, 10u});
    animated.animationTable[0].push_back({43u, 10u});
    allocationsBeforeFailure.store(0);
    ayt::ay2d::tickTilemapAnimation(animated, 0);
    if (animated.hasBeenTicked
        || !animated.animationState.currentFrameIdx.empty()
        || !animated.animationState.elapsedMs.empty()) {
        std::puts("Animation first-tick allocation failure changed state");
        return 26;
    }
    ayt::ay2d::tickTilemapAnimation(animated, 0);
    if (!animated.hasBeenTicked
        || animated.animationState.currentFrameIdx.size() != 1u
        || animated.animationState.elapsedMs.size() != 1u) {
        std::puts("Animation first-tick retry failed");
        return 27;
    }
    animated.animationTable.resize(2u);
    ayt::ay2d::tickTilemapAnimation(animated, 600);
    allocationsBeforeFailure.store(1);
    ayt::ay2d::tickTilemapAnimation(animated, 10'000);
    if (animated.lastTickUs != 600
        || animated.subMillisecondUs != 600u
        || animated.animationState.currentFrameIdx.size() != 1u
        || animated.animationState.elapsedMs.size() != 1u
        || animated.animationState.currentFrameIdx[0] != 0u) {
        std::puts("Animation state-growth failure advanced the clock");
        return 28;
    }
    ayt::ay2d::tickTilemapAnimation(animated, 10'000);
    if (animated.lastTickUs != 10'000
        || animated.subMillisecondUs != 0u
        || animated.animationState.currentFrameIdx.size() != 2u
        || animated.animationState.elapsedMs.size() != 2u
        || animated.animationState.currentFrameIdx[0] != 1u) {
        std::puts("Animation state-growth retry failed");
        return 29;
    }
    std::puts("World2D allocation failure checks passed");
    return 0;
}
