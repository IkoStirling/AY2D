cmake_minimum_required(VERSION 3.15)

project(AY2D_Tests
    VERSION 0.1.0
    DESCRIPTION "AY2D CPU runtime and authoring unit tests"
)

set(TEST_TARGET AY2D_Tests)

# ---------------------------------------------------------------------------
# Phase 1+ test target layout (mirrors AYPhysics/unittest/CMakeLists.txt):
#
#   * Each Test_<Subject>.cpp is a STAND-ALONE translation unit (one
#     file = one TU). This follows the AYPhysics CLAUDE.md rule
#     "每个 Test_*.cpp 是一个独�?TU (避免 MSVC include-order 问题, �?#     �?AYAudio 范本)".
#
#   * Tests link the AY2D static library and inherit its PUBLIC include
#     path. The earlier INTERFACE-only phase is retained in design history.
#
#   * AYTest comes from AYFoundation/AYTest/CMakeLists.txt. AY2D depends
#     on AYTest via target_link_libraries(... AYTest) and a small set of
#     public-include paths (see CLAUDE.md "新增模块要求").
# ---------------------------------------------------------------------------

add_executable(${TEST_TARGET}
    main.cpp
    Test_RoomAssembly2D.cpp
    Test_RoomAssemblyDocument2D.cpp
    Test_RoomAssemblyResource2D.cpp
    Test_RoomAssemblyCook2D.cpp
    Test_RoomAssemblyCookTree2D.cpp
    Test_TileEditJournal2D.cpp
    Test_TileWalkGrid2D.cpp
    Test_TileWalkWorldBlockers2D.cpp
    Test_TileOverlayCheckpoint2D.cpp
    Test_TileMixtureHeatCheckpoint2D.cpp
    Test_TileMatterTransaction2D.cpp
    Test_TileMixtureTransaction2D.cpp
    Test_MatterGrid2D.cpp
    Test_MatterMixture2D.cpp
    Test_MixtureRegionAdvance2D.cpp
    Test_MixtureRegionCheckpoint2D.cpp
    Test_MixtureChunkImage2D.cpp
    Test_MixtureSnapshotCodec2D.cpp
    Test_MixtureFacilityCheckpoint2D.cpp
    Test_MixtureFacilityLayoutCheckpoint2D.cpp
    Test_MixtureBoundaryTransfer2D.cpp
    Test_FacilityNetwork2D.cpp
    Test_FacilityLogic2D.cpp
    Test_FacilityMatterExchange2D.cpp
    Test_MixtureFacilityExchange2D.cpp
    Test_MixtureFacilityHeat2D.cpp
    Test_MixtureFacilityHeatCheckpoint2D.cpp
    Test_ControlledFacilityExchange2D.cpp
    Test_ParametricSpriteRig2D.cpp
    Test_TrackingParameterMap2D.cpp
    Test_ParametricSpriteDocument2D.cpp
    Test_ParametricSpriteResource2D.cpp
    Test_ParametricSpritePackage2D.cpp
    Test_ActionClip2D.cpp
    # Phase 1+ stubs �?these exercise the placeholder public headers
    # shipped in include/AY2D/*.h (design.md §0 Phase 0 exit: 4 placeholder
    # headers). The tests assert the placeholders compile + instantiate;
    # functional assertions arrive with Phase 2 implementation.
    Test_TileCoord.cpp
    Test_CollisionFlags.cpp
    Test_TileIdPackMode.cpp
    # Phase 2 functional tests �?exercise the real .cpp implementations
    # (src/AYTilemap.cpp, src/AYInMemoryTilemapChunkSource.cpp,
    #  include/AY2D/TileSamplerUV.h header-only math). These are the
    # first tests with non-trivial state setup; AYTest's TU isolation
    # means each file gets fresh state.
    Test_Tilemap.cpp
    Test_TilemapChunkAssembly.cpp
    Test_ChunkSourceReplace.cpp
    Test_TileSamplerUV.cpp
    Test_InMemoryTilemapChunkSource.cpp
    # Phase 3 in-AY2D tests �?exercise the real-impl promotions
    # (AYWorld2D, AYCamera, ChunkRequestHandle, Ay2DCounters).
    Test_World2D.cpp
    Test_OrthographicCamera.cpp
    Test_ChunkRequestHandle.cpp
    Test_Counters.cpp
    # Phase 3B in-AY2D tests �?animation table + Sprite real impl.
    # design.md §13.7. No cross-module PRs.
    Test_TilemapAnimation.cpp
    Test_Sprite.cpp
    # Phase 3C in-AY2D tests �?counters real-wired onto mutation
    # paths. design.md §13.8 / §14. Tests use the actual owner
    # objects (World2D / Tilemap / InMemoryTilemapChunkSource) so
    # the deltas are produced by real code, not manual stand-ins.
    Test_CountersWired.cpp
    # Phase 3D in-AY2D tests �?batch tile-fill APIs
    # (setTileRange / fillTile / copyTileRange / gridRect).
    # design.md §13.9 / §15. One batch operation = one mutation
    # event; partial clamp is allowed; width-mismatch is no-op.
    Test_TilemapBatch.cpp
    # Phase 3E in-AY2D tests �?world↔cell coordinate math
    # (worldToCell / cellToWorld / aabbOverlappingCells /
    # isCellInWorldBounds + world-coord setTile/getTile/setTileRange
    # overloads on Tilemap). design.md §13.10 / §16. Pure math,
    # no cross-module deps, no bgfx. No new AYMath module link
    # needed �?AYMath is already linked for AYOrthographicCamera.
    Test_TileMath.cpp
    # Phase 3F in-AY2D tests - sprite scene AABB cull + stable
    # sort + emit. design.md §13.11 / §17. The helper is a pure
    # data-carrier builder. The standalone engine demo translates
    # SpriteDrawCmd into DrawItem payload;
    # production AYEntity SpriteRenderSystem builds draws directly.
    # No new AYRenderer dependency is added to AY2D.
    Test_SpriteCulling.cpp
    # Phase 3G in-AY2D tests - chunk-source budget gates
    # (setCapacity / setMaxIoBytesPerSec / setBudget) + the
    # 10th chunk_io_reject counter. design.md §13.12 / §18.
    # LRU-only wire; Distance / TimeWindow deferred to Phase 4
    # streaming PR (R-3G.1). Tests use advanceWindowForTest
    # helper for deterministic rate-gate rollover (R-3G.7).
    Test_ChunkSourceBudget.cpp
    # Phase 5 in-AY2D tests - collision types (Ray2D /
    # RaycastHit2D / ITileCollisionQuery) +
    # TilemapCollisionQueryAdapter + the flagsAtRaw Empty
    # regression. design.md §13.13 / §8.1. No cross-module PR.
    Test_TileCollisionQuery.cpp
    # P3H.2 in-AY2D tests - World2DSnapshot value type +
    # TilemapEntryView (replaces IWorld2DDebug vtable plan).
    # design.md §13.14. TilemapBinding deprecated (covered
    # implicitly via warning-on-use).
    Test_World2DSnapshot.cpp
    # P3G.2a in-AY2D tests - maxChunksCpuSoftCap
    # (in-AY2D CPU soft cap, evict-down-to) +
    # chunk_io_residency_reject counter. design.md §13.15.
    # No new AYMath dep; counter appended to Ay2DCounters.
    Test_CpuSoftCap.cpp
    # P3G.1 partial in-AY2D tests - counter scaffolding
    # (evictions_distance / _time_window / _lru) +
    # non-LRU setBudget log warning. design.md §13.16.
    # R-3G.1 lock intact; full Distance / TimeWindow wire
    # stays deferred to the cross-module Phase 4 PR.
    Test_BudgetPolicyCounters.cpp
    # P3D.2 in-AY2D tests - aabbOfCell centered on cellToWorld
    # per R-3E.5 (regression for the naive corner-port bug).
    # design.md §13.17.
    Test_AabbOfCell.cpp
    # P3H.1 in-AY2D tests - SpriteSheet thin wrapper
    # (AtlasDesc + path). design.md §13.18. Reuses
    # AYTileSamplerUV::tileUV; no new UV derivation logic.
    Test_SpriteSheet.cpp
    # P3H.3 in-AY2D tests - foreachTilemapView read-only
    # visitor (TilemapEntryView; no Entry& exposure, no
    # resource field). design.md §13.19. The visitor is
    # header-inline on World2D.
    Test_ForeachTilemapView.cpp
    # P3I.1 in-AY2D tests - blockedTileIds + flagsAtRaw
    # data-side wire (§13.20 / §13.PF C6-R1 amendment).
    # Consumer side (AYPhysics isBlocked) stays cross-module
    # per §4.2.1. No new deps.
    Test_TilemapBlockedTileIds.cpp
    # P3I.2 in-AY2D tests - removeTilemap chunk-source purge
    # (§13.21 + §18.4 one-source-per-tilemap). LRU-coherent
    # counter bumps via evictDownTo(0); pending cancel does
    # NOT inflate evictions_lru (L-3I-4). swapTilemap stays
    # no-purge (§13.15).
    Test_World2DRemoveTilemapPurge.cpp
    # P3I.4 in-AY2D tests - World2DSnapshot::diff
    # (§13.23). O(1) fast path on matching resourceEpoch;
    # sort+two-pointer merge for add/remove/swap; ABA case
    # (same id, different generation) lands in added+removed,
    # never modified. No new deps; uses live World2D +
    # World2DSnapshot::build for deltas.
    Test_World2DSnapshotDiff.cpp
    # P3J.1 in-AY2D tests - KI-3I-1 fix: eraseByKey bumps
    # evictions_lru so the per-key helper matches the bulk-path
    # semantics. design.md §13.24 / §18.7. The bulk paths
    # (evictIfNeeded / evictDownTo) use direct cache.erase()
    # so the new bump is not double-counted.
    Test_ChunkSourceEraseByKey.cpp
    # P3J.2 in-AY2D tests - SpriteDrawCmd POD layout
    # static_assert (sizeof 112B + trivially_copyable +
    # standard_layout + offsetof audit). design.md §13.26.
    # Test-only, no surface change. Layout lock promotes the
    # existing §17.3 layout comment to compile-time + runtime.
    Test_SpriteDrawCmdLayout.cpp
    # P3J.3 in-AY2D tests - AtlasDesc validator coverage
    # (isValidAtlasDesc 6 reject conditions + 1 happy path +
    # L-8 gutter boundary + filter/wrap defaults). design.md
    # §13.27. Test-only, no surface change. Existing
    # Test_TileSamplerUV locks 2/6 rejects + happy path;
    # P3J.3 promotes the remaining 4 rejects + boundary.
    Test_AtlasDescValidator.cpp
    # P3J.5 in-AY2D tests - EvictionPolicy enum reserved
    # values (uint8_t underlying type + canonical codes
    # 0/1/2 + 0xFF reserved sentinel + TilemapBudget defaults).
    # design.md §13.29. Test-only, no surface change.
    Test_EvictionPolicyEnum.cpp
    # P3J.6 in-AY2D tests - TileLoadState enum coverage
    # (uint8_t underlying + canonical codes 0/1/2/3 +
    # 0xFF reserved sentinel + Tilemap default Unloaded).
    # design.md §13.30. Test-only, no surface change.
    Test_TileLoadStateEnum.cpp
    # P3J.9 in-AY2D tests - chunk-row coalesce
    # (requestChunkRow half-open range + per-coord dedup +
    # rate-gate honored per accepted chunk). design.md
    # §13.33. The only surface-changing slice in Phase 3J;
    # new method on InMemoryTilemapChunkSource.
    Test_ChunkSourceRowCoalesce.cpp
    Test_EngineSkeletonRuntime.cpp
    Test_SimLane.cpp
    Test_DeterministicGrid2D.cpp
    Test_TilemapEditorCore.cpp
    Test_TilemapPreviewClock.cpp
    Test_TilemapEditorStartup.cpp
    Test_TiledMapExchange.cpp
    Test_SpriteAnimationAuthoring.cpp
    Test_SpriteClip2D.cpp
    Test_SpritePixelScale2D.cpp
    Test_SpriteDepthSort2D.cpp
    Test_SpriteClipRouteDocument2D.cpp
    Test_SpriteClipResource2D.cpp
    Test_SpriteClipPackage2D.cpp
)

target_link_libraries(${TEST_TARGET} PRIVATE
    AY2D
    AY2DEditorCore
    AY2DRoomResources
    AY2DPuppetResources
    AY2DSpriteClipCodec
    AY2DSpriteClipResources
    AYTest
    # Phase 3 added AYMath: AYOrthographicCamera now carries
    # `ayt::math::Float4x4` view/projection matrices (design.md §3).
    # The library is the dependency; we don't redeclare the type.
    AYMath
    # No AYResource / AYEntity link yet �?those land with the
    # cross-module PRs (design.md §4.2.1).
)

target_include_directories(${TEST_TARGET} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_compile_definitions(${TEST_TARGET} PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(${TEST_TARGET} PRIVATE /W4 /wd4200)
else()
    target_compile_options(${TEST_TARGET} PRIVATE -Wall -Wextra -Wpedantic)
endif()

ay_add_test(${TEST_TARGET})

# Separate process: a scoped global allocator fault must not affect the
# ordinary AY2D_Tests executable or its test framework.
add_executable(AY2D_AllocationTests Test_World2DAllocationFailure.cpp)
target_link_libraries(AY2D_AllocationTests PRIVATE AY2D AY2DEditorCore)
target_compile_definitions(AY2D_AllocationTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
ay_add_test(AY2D_AllocationTests)
