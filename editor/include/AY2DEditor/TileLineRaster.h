#pragma once

#include <cstdint>

namespace ayt::ay2d::editor {

// One cell per step, both endpoints included. Shared by line preview and paint.
template <typename Visit>
void forEachTileLineCell(uint32_t firstCol, uint32_t firstRow,
                         uint32_t lastCol, uint32_t lastRow,
                         Visit&& visit)
{
    int64_t x = firstCol;
    int64_t y = firstRow;
    const int64_t endX = lastCol;
    const int64_t endY = lastRow;
    const int64_t dx = x < endX ? endX - x : x - endX;
    const int64_t dy = y < endY ? endY - y : y - endY;
    const int64_t stepX = x < endX ? 1 : -1;
    const int64_t stepY = y < endY ? 1 : -1;
    int64_t error = dx - dy;
    for (;;) {
        visit(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
        if (x == endX && y == endY) break;
        const int64_t doubled = error * 2;
        if (doubled > -dy) {
            error -= dy;
            x += stepX;
        }
        if (doubled < dx) {
            error += dx;
            y += stepY;
        }
    }
}

} // namespace ayt::ay2d::editor
