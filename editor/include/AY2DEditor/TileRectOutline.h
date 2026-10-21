#pragma once

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ayt::ay2d::editor {

// Enumerates each cell of an inclusive one-cell-wide perimeter once.
// Callers clip or validate bounds against their document first.
template <typename Visit>
void forEachTileRectOutlineCell(uint32_t firstCol, uint32_t firstRow,
                                uint32_t lastCol, uint32_t lastRow,
                                Visit&& visit) {
    const uint32_t minCol = std::min(firstCol, lastCol);
    const uint32_t maxCol = std::max(firstCol, lastCol);
    const uint32_t minRow = std::min(firstRow, lastRow);
    const uint32_t maxRow = std::max(firstRow, lastRow);
    for (uint32_t col = minCol; col <= maxCol; ++col) {
        visit(col, minRow);
        if (maxRow != minRow) visit(col, maxRow);
    }
    for (uint32_t row = minRow + 1u; row < maxRow; ++row) {
        visit(minCol, row);
        if (maxCol != minCol) visit(maxCol, row);
    }
}

} // namespace ayt::ay2d::editor
