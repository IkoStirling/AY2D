#pragma once

#include "AY2D/MatterMixture2D.h"
#include "AY2D/TileEditJournal2D.h"

#include <array>
#include <span>
#include <vector>

namespace ayt::ay2d {

struct TileMixtureEdit2D {
    TileEdit2D tile;
    MixtureCell2D expectedMatter;
    MixtureCell2D replacementMatter;
};

struct TileMixtureToken2D {
    TileEditToken2D tile;
    std::uint64_t matterTick = 0;
    std::uint64_t matterChecksum = 0;
    bool operator==(const TileMixtureToken2D&) const = default;
};

enum class TileMixtureStatus2D : std::uint8_t {
    Ok, Invalid, StaleTile, StaleMatter, ExternalMutation, Capacity, Conservation
};

enum class TileMixtureExchange2D : std::uint8_t {
    Conserve, ExplicitSourceSink
};

struct TileMixtureResult2D {
    TileMixtureStatus2D status = TileMixtureStatus2D::Invalid;
    bool committed = false;
    TileMixtureToken2D token;
    std::vector<ChunkCoord> matterChunks;
    std::array<std::int64_t, kMaximumMatterSpecies2D> gasDelta{}, liquidDelta{};
    std::int64_t heatDelta = 0;
};

/// Capture the paired terrain revision and complete matter state identity.
/// Save both with one region checkpoint; a solver step invalidates this token.
[[nodiscard]] TileMixtureToken2D captureTileMixtureToken2D(
    const TileEditJournal2D& journal, const MatterMixture2D& matter) noexcept;

/// Stage up to 4096 distinct cells and publish Tilemap IDs plus multi-species
/// matter together. By default every species' gas/liquid mass and heat must
/// balance across the batch. ExplicitSourceSink permits a game-accounted
/// exchange and reports its signed deltas. At least one tile ID must change
/// when matter changes, so journal revisions cover every committed edit.
/// Only one owner may mutate/observe the journal and matter during this call.
[[nodiscard]] TileMixtureResult2D applyTileMixtureEdits2D(
    TileEditJournal2D& journal, MatterMixture2D& matter,
    TileMixtureToken2D expected, std::span<const TileMixtureEdit2D> edits,
    TileMixtureExchange2D exchange = TileMixtureExchange2D::Conserve) noexcept;

} // namespace ayt::ay2d
