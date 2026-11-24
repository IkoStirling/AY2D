cmake_minimum_required(VERSION 3.20)

project(AY2D
    VERSION 0.3.0
    DESCRIPTION "AY2D — CPU 2D world, tilemap, sprite and orthographic camera subsystem"
)

# ----------------------------------------------------------------------------
# Current build: a CPU-focused static library, an authoring-core target,
# module tests and standalone demos. Renderer/ECS integration is owned by
# AYRenderer/AYEntity rather than by this target. Earlier Phase 0 notes in
# design.md are historical milestones, not the present CMake state.
# ----------------------------------------------------------------------------

set(MODULE_NAME AY2D)
add_subdirectory(frame-sequence)
add_subdirectory(lip-sync)

# CPU implementation files. Header-only types are available to consumers
# through AY2D's PUBLIC include path.
set(SRC_FILES
    src/AYSpriteClip2D.cpp            # named variable-duration pixel sprite clips
    src/AYSpriteClipSequence2D.cpp    # looping base plus temporary one-shot presentation
    src/AYSpriteClipMap2D.cpp         # explicit action/facing to clip routes
    src/AYRoomAssembly2D.cpp           # bounded seeded room graph and tilemap handoff
    src/AYActionClip2D.cpp             # fixed-step authored 2D action clips
    src/AYActionTileBlockers2D.cpp     # local Tilemap blocker extraction for action sweeps
    src/AYTileEditJournal2D.cpp        # bounded revisioned tile edits
    src/AYTileWalkGrid2D.cpp           # bounded dirty-chunk cardinal routing
    src/AYTileWalkWorldBlockers2D.cpp  # world AABBs to transient route blockers
    src/AYTileOverlayCheckpoint2D.cpp  # authored-map-relative terrain save overlay
    src/AYTileMixtureHeatCheckpoint2D.cpp # atomic terrain and mixture/facility/heat restore
    src/AYTileMatterTransaction2D.cpp  # atomic terrain and matter publication
    src/AYTileMixtureTransaction2D.cpp # atomic terrain and multi-species publication
    src/AYMatterGrid2D.cpp             # conservative finite matter field
    src/AYMatterMixture2D.cpp          # bounded multi-substance gas/liquid/heat field
    src/AYMixtureRegionAdvance2D.cpp   # budgeted atomic active-region stepping
    src/AYMixtureRegionCheckpoint2D.cpp # atomic multi-region save and restore
    src/AYMixtureChunkImage2D.cpp      # dirty mixture chunks to RGBA8 presentation pixels
    src/AYMixtureSnapshotCodec2D.cpp   # compact versioned mixture save bytes
    src/AYMixtureFacilityCheckpoint2D.cpp # atomic mixture/facility checkpoint
    src/AYMixtureFacilityLayoutCheckpoint2D.cpp # persist conduit bindings and valves
    src/AYMixtureBoundaryTransfer2D.cpp # atomic multi-substance region transfer
    src/AYMatterBoundaryTransfer2D.cpp # atomic directed cross-region transfer
    src/AYFacilityNetwork2D.cpp        # bounded facility resource bus
    src/AYFacilityTransport2D.cpp      # directed capacity-limited network flow
    src/AYFacilityLogic2D.cpp          # delayed cardinal automation signals
    src/AYFacilityMatterExchange2D.cpp # atomic matter pump and conduit step
    src/AYMixtureFacilityExchange2D.cpp # atomic multi-substance conduit step
    src/AYMixtureFacilityHeat2D.cpp # stored thermal energy through mixing buses
    src/AYMixtureFacilityHeatCheckpoint2D.cpp # AYMH joint stored-heat checkpoint
    src/AYControlledFacilityExchange2D.cpp # atomic signal-gated conduit step
    src/AYParametricSpriteRig2D.cpp  # bounded layered 2D avatar pose evaluator
    src/AYTrackingParameterMap2D.cpp # backend-neutral capture-channel mapping
    src/AYTilemap.cpp                    # loadChunkFromSource + chunk-width-mismatch guard
    src/AYInMemoryTilemapChunkSource.cpp # LRU cache + put/get/cancel/evict
    src/AYWorld2D.cpp                    # addTilemap / removeTilemap / swapTilemap + resourceEpoch
    src/AYWorld2DSnapshot.cpp            # P3H.2: World2DSnapshot::build (value-type)
    src/AYTilemapAnimation.cpp           # Phase 3B: tick + resolveAnimatedTileId
    src/AYTilemapBatch.cpp               # Phase 3D: setTileRange / fillTile / copyTileRange + gridRect
    src/AYSpriteCulling.cpp               # Phase 3F: buildSpriteScene (AABB + layer + stable_sort)
    src/AYTileCollision.cpp              # Phase 5: Ray2D::pointAt out-of-line
    src/AYTilemapCollisionAdapter.cpp    # Phase 5: ITileCollisionQuery concrete adapter
    src/AYSimTileState.cpp               # Phase 7: ordered fixed-point tile gameplay state
    src/AYTileLockstepSession.cpp        # Phase 7: frame input barrier + checksum
    src/AYDeterministicGrid2D.cpp        # Phase 7: fixed AABB/grid collision backend
)

# Keep CPU implementation in one static archive. Public headers have no
# direct bgfx/bx dependency; the guard below verifies that boundary.
add_library(${MODULE_NAME} STATIC ${SRC_FILES})

target_include_directories(${MODULE_NAME} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    # Public headers live flat under `include/` (matches sibling
    # convention: AYPhysics/AYRenderer put public headers directly in
    # `include/` with no subdirectory). Consumers write
    # `#include "AY2D/World2D.h"` (no namespace prefix in the include path)
    # or use the umbrella `#include <AY2D.h>`.
    #
    # PUBLIC makes this path available to the static library's own
    # sources and to consumers. See design.md §2.2 / §4 boundaries.
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# Tilemap is a public value type. Bump this whenever its object layout changes
# so incremental builds recompile every consumer instead of retaining an old
# inline special-member COMDAT from a partially rebuilt static-library graph.
target_compile_definitions(${MODULE_NAME} PUBLIC AY2D_TILEMAP_LAYOUT_VERSION=3)

# Phase 2 keeps the AYFoundation PUBLIC dep list minimal:
# AY2D's pure-CPU implementation is intentionally self-contained
# (std::* containers only). Phase 3A added `AYMath` for
# `OrthographicCamera` (`ayt::math::Float4x4` view/proj matrices,
# design.md §3); Phase 3E reuses the same `AYMath` dep for the
# new `ayt::math::FVector2` surface in `AY2D/TileMath.h` / world-
# coord `setTile` overloads.
#
# AYResource, AYRenderer, AYEntity and AYPhysics integration live in their
# respective modules or bridge targets. Keep AY2D free of AYUI and bgfx.
#
# The PUBLIC keyword on `AYMath` is what carries both:
#   * the link-time symbol reference (so future consumers can use
#     `Float3x3` / `FVector2` through the AY2D umbrella), AND
#   * the AYMath PUBLIC include path (`AYMath/MathTypes.h`) so that
#     AY2D's own .cpp files can include the math header.
#
# P3G.1 partial (slice 4): also PUBLIC-link `AYLog` so the
# non-LRU `setBudget` warning can fire via `ayt::log::warn`.
# AYLog is in the §2.3 allowed-deps list (P3D sibling AYResource
# already uses it for "Invalid source path" + "Skeleton v1
# header truncated" warnings; mirrors the engine-wide pattern).
target_link_libraries(${MODULE_NAME} PUBLIC AYMath AYLog)

# Optional authoring-time bridge. The CPU renderer and ordinary action runtime
# remain independent of the deterministic Session kernel.
if(TARGET AYEntityDeterminismKernel)
    add_library(AY2DDeterministicActionBridge STATIC src/AYDeterministicActionClipBridge2D.cpp)
    target_include_directories(AY2DDeterministicActionBridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(AY2DDeterministicActionBridge PUBLIC AY2D AYEntityDeterminismKernel)
    target_compile_features(AY2DDeterministicActionBridge PUBLIC cxx_std_23)
    if(BUILD_TESTING)
        add_executable(AY2D_DeterministicActionBridgeTest unittest/Test_DeterministicActionBridge2D.cpp)
        target_link_libraries(AY2D_DeterministicActionBridgeTest PRIVATE AY2DDeterministicActionBridge)
        add_test(NAME AY2D_DeterministicActionBridgeTest COMMAND AY2D_DeterministicActionBridgeTest)
    endif()
endif()

# Every build of AY2D runs the public-header dependency guard.
add_dependencies(${MODULE_NAME} ay2d_check_no_bgfx_in_public_headers)

# Standalone authoring core. This is a separate target so AY2D's runtime
# dependency boundary remains CPU-only; both the standalone tool and the
# future AYEditor host can reuse the same document/history implementation.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/editor/CMakeLists.txt")
    add_subdirectory(editor)
endif()

# ----------------------------------------------------------------------------
# Public-header guard: ay2d_check_no_bgfx_in_public_headers
#
# This target produces a non-zero exit code if ANY header under
# include/AY2D/**/*.h (or .hpp) references `<bgfx/bgfx.h>`, `<bgfx/*.h>`,
# or `<bx/*.h>`, OR if a public header's transitive clang -M dependency
# tree contains any of those paths.
#
# Also callable directly via `cmake --build . --target
# ay2d_check_no_bgfx_in_public_headers`.
# ----------------------------------------------------------------------------
set(AY2D_PUBLIC_HEADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")

add_custom_target(ay2d_check_no_bgfx_in_public_headers
    COMMAND ${CMAKE_COMMAND}
        -DAYTGT_PUBLIC_HEADER_DIR="${AY2D_PUBLIC_HEADER_DIR}"
        -DAYTGT_MODULE_NAME="${MODULE_NAME}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckNoBgfxInPublicHeaders.cmake"
    COMMENT "AY2D public-header bgfx/bx leak guard (audit F-5)"
    VERBATIM
)

# ----------------------------------------------------------------------------
# AYTest integration (Phase 1+)
#
# AY2D follows the AYPhysics sibling pattern (see
# AYRuntime/AYPhysics/unittest/CMakeLists.txt and AY2D CLAUDE.md "新增模块
# 要求"):

#   * `enable_testing()` so CTest can find our test executables.
#   * `add_subdirectory(unittest)` gated on the directory existing, so a
#     sub-tree without any Test_*.cpp is silently skipped (it would
#     otherwise generate a "directory has no CMakeLists.txt" CMake
#     warning).
#   * Each Test_*.cpp is a stand-alone TU linked into a single
#     AY2D_Tests executable that pulls in AYTest + AY2D (and only the
#     dependencies a given test actually needs).
# ----------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/unittest/CMakeLists.txt")
    if(NOT DEFINED BUILD_TESTING OR BUILD_TESTING)
        enable_testing()
        add_subdirectory(unittest)
    endif()
else()
    # Phase 0 stub state — `unittest/` does not yet exist. Phase 1+ adds the
    # directory alongside the first real Test_*.cpp. Until then, do not
    # call enable_testing() at the module scope (root already enabled it
    # globally via its `enable_testing()` line before any
    # add_subdirectory(... AYRuntime/AY2D ...)).
    message(STATUS
        "AY2D — unittest/ not present yet; "
        "skipping enable_testing/add_subdirectory for Phase 0.")
endif()

# Optional GPU presentation bridge. The AY2D core remains CPU-only.
if(TARGET AYRenderer)
    add_subdirectory(render-bridge)
endif()

# ----------------------------------------------------------------------------
# CM-4 (2026-08-11): standalone 2D demo exe (刀 4). Gated on the
# directory existing so a subtree without demo/ stays buildable —
# mirrors the unittest gate above. The demo links AY2D + AYRenderer +
# AYEntity + AYResource + AYGameLoop. The reusable presentation bridge above
# may also translate evaluated puppet meshes and mixture chunks into Renderer
# resources; the direct World2D scene translation remains demo-local.
# ----------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/demo/CMakeLists.txt")
    add_subdirectory(demo)
endif()

message(STATUS "AY2D v0.3.0 (optional deterministic tile Sim package) — see ${CMAKE_CURRENT_SOURCE_DIR}/design.md")
