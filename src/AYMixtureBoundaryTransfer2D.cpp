#include "AY2D/MixtureBoundaryTransfer2D.h"

#include <algorithm>
#include <new>

namespace ayt::ay2d {
namespace {
std::uint64_t total(const std::array<std::uint32_t,kMaximumMatterSpecies2D>& values) noexcept {
    std::uint64_t result = 0;
    for (auto value : values) result += value;
    return result;
}
bool lessChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool sameChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
bool indexOf(const MixtureSnapshot2D& state, TileCoord coord, std::size_t& index) noexcept {
    if (coord.x < 0 || coord.y < 0 ||
        std::uint32_t(coord.x) >= state.cols || std::uint32_t(coord.y) >= state.rows)
        return false;
    index = std::size_t(coord.y) * state.cols + coord.x;
    return true;
}
void dirty(const MixtureSnapshot2D& before, const MixtureSnapshot2D& after,
           std::vector<ChunkCoord>& chunks) {
    for (std::size_t i = 0; i < before.cells.size(); ++i) {
        if (before.cells[i] == after.cells[i]) continue;
        const auto x = std::uint32_t(i % before.cols), y = std::uint32_t(i / before.cols);
        chunks.push_back({std::int32_t(x / MatterGrid2D::kDirtyChunkWidth),
                          std::int32_t(y / MatterGrid2D::kDirtyChunkWidth)});
    }
    std::sort(chunks.begin(),chunks.end(),lessChunk);
    chunks.erase(std::unique(chunks.begin(),chunks.end(),sameChunk),chunks.end());
}
}

MixtureBoundaryReport2D transferMixtureBoundary2D(
    MatterMixture2D& first, MatterMixture2D& second,
    std::span<const MixtureBoundaryTransfer2D> transfers) noexcept {
    const auto fail = [&](MatterError2D error) {
        MixtureBoundaryReport2D result; result.error = error; result.tick = first.tick();
        return result;
    };
    if (&first == &second || !first.speciesCount() ||
        first.speciesCount() != second.speciesCount() ||
        first.tick() != second.tick() || transfers.size() > 256)
        return fail(MatterError2D::Invalid);
    try {
        const auto firstBefore = first.snapshot(), secondBefore = second.snapshot();
        if (firstBefore.speciesIds != secondBefore.speciesIds)
            return fail(MatterError2D::Invalid);
        auto firstNext = firstBefore, secondNext = secondBefore;
        MixtureBoundaryReport2D result; result.tick = first.tick();
        for (const auto& transfer : transfers) {
            auto& sourceGrid = transfer.fromFirst ? firstNext : secondNext;
            auto& destinationGrid = transfer.fromFirst ? secondNext : firstNext;
            std::size_t sourceIndex = 0, destinationIndex = 0;
            if (!indexOf(sourceGrid,transfer.source,sourceIndex) ||
                !indexOf(destinationGrid,transfer.destination,destinationIndex))
                return fail(MatterError2D::Invalid);
            auto& source = sourceGrid.cells[sourceIndex];
            auto& destination = destinationGrid.cells[destinationIndex];
            const auto gas = total(transfer.gas), liquid = total(transfer.liquid);
            if ((!gas && !liquid && !transfer.heat) ||
                (gas + liquid && (source.solid || destination.solid)) ||
                gas > MatterGrid2D::kMaxMass - total(destination.gas) ||
                liquid > MatterGrid2D::kMaxMass - total(destination.liquid) ||
                transfer.heat > std::uint64_t(MatterGrid2D::kMaxHeat) ||
                source.heat - std::int64_t(transfer.heat) < -MatterGrid2D::kMaxHeat ||
                destination.heat + std::int64_t(transfer.heat) > MatterGrid2D::kMaxHeat)
                return fail(MatterError2D::Capacity);
            for (std::uint32_t s = 0; s < MatterMixture2D::kMaxSpecies; ++s) {
                if (s >= first.speciesCount() && (transfer.gas[s] || transfer.liquid[s]))
                    return fail(MatterError2D::Invalid);
                if (transfer.gas[s] > source.gas[s] ||
                    transfer.liquid[s] > source.liquid[s])
                    return fail(MatterError2D::Capacity);
            }
            for (std::uint32_t s = 0; s < first.speciesCount(); ++s) {
                source.gas[s] -= transfer.gas[s]; destination.gas[s] += transfer.gas[s];
                source.liquid[s] -= transfer.liquid[s];
                destination.liquid[s] += transfer.liquid[s];
                result.gasMoved[s] += transfer.gas[s];
                result.liquidMoved[s] += transfer.liquid[s];
            }
            source.heat -= std::int64_t(transfer.heat);
            destination.heat += std::int64_t(transfer.heat);
            result.heatMoved += transfer.heat;
        }
        MatterMixture2D stagedFirst, stagedSecond;
        auto error = stagedFirst.restore(firstNext);
        if (error != MatterError2D::None) return fail(error);
        error = stagedSecond.restore(secondNext);
        if (error != MatterError2D::None) return fail(error);
        dirty(firstBefore,firstNext,result.firstDirtyChunks);
        dirty(secondBefore,secondNext,result.secondDirtyChunks);
        first.swapState(stagedFirst); second.swapState(stagedSecond);
        return result;
    } catch (const std::bad_alloc&) { return fail(MatterError2D::Capacity); }
}

} // namespace ayt::ay2d
