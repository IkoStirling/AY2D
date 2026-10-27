#include "AY2D/MixtureChunkImage2D.h"

#include <algorithm>
#include <new>

namespace ayt::ay2d {
namespace {
constexpr std::uint32_t kWidth = MatterGrid2D::kDirtyChunkWidth;

bool lessChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool sameChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
std::uint8_t blend(std::uint32_t from, std::uint32_t to,
                   std::uint32_t amount) noexcept {
    return std::uint8_t((from * (255 - amount) + to * amount + 127) / 255);
}
}

MixtureVisualError2D rasterizeMixtureChunks2D(
    const MatterMixture2D& grid, std::span<const ChunkCoord> chunks,
    const MixtureVisualStyle2D& style,
    std::vector<MixtureChunkImage2D>& out) noexcept {
    if (!grid.cols() || !grid.rows() || chunks.size() > 1024 ||
        !style.opaqueAtMass || style.opaqueAtMass > 2 * MatterGrid2D::kMaxMass ||
        style.hotAtTemperature <= 0 ||
        style.hotAtTemperature > MatterGrid2D::kMaxHeat ||
        style.coldAtTemperature >= 0 ||
        style.coldAtTemperature < -MatterGrid2D::kMaxHeat)
        return MixtureVisualError2D::Invalid;
    for (std::uint32_t s = 0; s < kMaximumMatterSpecies2D; ++s)
        if (style.speciesIds[s] != grid.speciesIdAt(s))
            return MixtureVisualError2D::Invalid;
    const auto maxX = (grid.cols() - 1) / kWidth;
    const auto maxY = (grid.rows() - 1) / kWidth;
    for (const auto chunk : chunks)
        if (chunk.x < 0 || chunk.y < 0 ||
            std::uint32_t(chunk.x) > maxX || std::uint32_t(chunk.y) > maxY)
            return MixtureVisualError2D::Invalid;
    try {
        std::vector<ChunkCoord> ordered(chunks.begin(),chunks.end());
        std::sort(ordered.begin(),ordered.end(),lessChunk);
        ordered.erase(std::unique(ordered.begin(),ordered.end(),sameChunk),ordered.end());
        std::vector<MixtureChunkImage2D> candidate;
        candidate.reserve(ordered.size());
        for (const auto chunk : ordered) {
            MixtureChunkImage2D image;
            image.chunk = chunk;
            const auto originX = std::uint32_t(chunk.x) * kWidth;
            const auto originY = std::uint32_t(chunk.y) * kWidth;
            image.validCols = std::min(kWidth,grid.cols() - originX);
            image.validRows = std::min(kWidth,grid.rows() - originY);
            for (std::uint32_t y = 0; y < image.validRows; ++y)
                for (std::uint32_t x = 0; x < image.validCols; ++x) {
                    const auto& cell = *grid.cell({std::int32_t(originX+x),
                                                   std::int32_t(originY+y)});
                    const auto offset = (std::size_t(y) * kWidth + x) * 4;
                    auto* pixel = image.rgba.data() + offset;
                    if (cell.solid) {
                        pixel[0]=style.solid.r; pixel[1]=style.solid.g;
                        pixel[2]=style.solid.b; pixel[3]=style.solid.a;
                        continue;
                    }
                    std::uint64_t total = 0, red = 0, green = 0, blue = 0,
                                  alpha = 0;
                    for (std::uint32_t s = 0; s < grid.speciesCount(); ++s) {
                        const auto add = [&](std::uint32_t mass,
                                             MixtureVisualColor2D color) {
                            total += mass;
                            red += std::uint64_t(mass) * color.r;
                            green += std::uint64_t(mass) * color.g;
                            blue += std::uint64_t(mass) * color.b;
                            alpha += std::uint64_t(mass) * color.a;
                        };
                        add(cell.gas[s],style.gas[s]);
                        add(cell.liquid[s],style.liquid[s]);
                    }
                    if (!total) continue;
                    std::uint32_t r = std::uint32_t(red / total);
                    std::uint32_t g = std::uint32_t(green / total);
                    std::uint32_t b = std::uint32_t(blue / total);
                    const auto temperature = cell.heat / cell.heatCapacity;
                    if (temperature > 0) {
                        const auto tint = std::min<std::uint64_t>(
                            style.maximumHeatTint,
                            std::uint64_t(temperature) * style.maximumHeatTint /
                                std::uint64_t(style.hotAtTemperature));
                        r=blend(r,255,std::uint32_t(tint));
                        g=blend(g,64,std::uint32_t(tint));
                        b=blend(b,0,std::uint32_t(tint));
                    } else if (temperature < 0) {
                        const auto tint = std::min<std::uint64_t>(
                            style.maximumHeatTint,
                            std::uint64_t(-temperature) * style.maximumHeatTint /
                                std::uint64_t(-style.coldAtTemperature));
                        r=blend(r,0,std::uint32_t(tint));
                        g=blend(g,128,std::uint32_t(tint));
                        b=blend(b,255,std::uint32_t(tint));
                    }
                    const auto density = std::min<std::uint64_t>(255,
                        total * 255 / style.opaqueAtMass);
                    pixel[0]=std::uint8_t(r); pixel[1]=std::uint8_t(g);
                    pixel[2]=std::uint8_t(b);
                    pixel[3]=std::uint8_t((alpha * density + total * 255 / 2) /
                        (total * 255));
                }
            candidate.push_back(std::move(image));
        }
        out.swap(candidate);
        return MixtureVisualError2D::None;
    } catch (const std::bad_alloc&) { return MixtureVisualError2D::Capacity; }
}

} // namespace ayt::ay2d
