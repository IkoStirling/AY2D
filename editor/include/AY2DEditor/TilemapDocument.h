#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

struct TileAnimationFrame {
    uint32_t tileId = 0;
    uint32_t durationMs = 0;

    bool operator==(const TileAnimationFrame&) const = default;
};

class TilemapDocument {
public:
    struct Snapshot {
        uint32_t cols = 0;
        uint32_t rows = 0;
        uint32_t tileWidth = 0;
        uint32_t tileHeight = 0;
        uint32_t defaultTileId = 0;
        std::vector<uint32_t> tiles;
        std::map<uint32_t, uint32_t> collisionFlags;
        std::map<uint32_t, std::vector<TileAnimationFrame>> animations;

        bool operator==(const Snapshot&) const = default;
    };

    bool create(uint32_t cols, uint32_t rows,
                uint32_t tileWidth, uint32_t tileHeight,
                uint32_t defaultTileId = 0u);
    bool resize(uint32_t cols, uint32_t rows,
                uint32_t tileWidth, uint32_t tileHeight,
                uint32_t defaultTileId);
    bool load(const std::string& path, std::string* error = nullptr);
    bool save(const std::string& path = {}, std::string* error = nullptr);

    [[nodiscard]] uint32_t cols() const noexcept { return _state.cols; }
    [[nodiscard]] uint32_t rows() const noexcept { return _state.rows; }
    [[nodiscard]] uint32_t tileWidth() const noexcept { return _state.tileWidth; }
    [[nodiscard]] uint32_t tileHeight() const noexcept { return _state.tileHeight; }
    [[nodiscard]] uint32_t defaultTileId() const noexcept {
        return _state.defaultTileId;
    }
    [[nodiscard]] bool dirty() const noexcept { return _dirty; }
    [[nodiscard]] const std::string& path() const noexcept { return _path; }

    [[nodiscard]] uint32_t tileAt(uint32_t col, uint32_t row) const noexcept;
    bool paint(uint32_t col, uint32_t row, uint32_t tileId) noexcept;
    uint32_t floodFill(uint32_t col, uint32_t row, uint32_t tileId);
    bool setCollisionFlags(uint32_t tileId, uint32_t flags);
    bool setAnimation(uint32_t sourceTileId,
                      std::vector<TileAnimationFrame> frames);

    [[nodiscard]] uint32_t collisionFlagsFor(uint32_t tileId) const noexcept;
    [[nodiscard]] const std::map<uint32_t, uint32_t>& collisionFlags() const noexcept {
        return _state.collisionFlags;
    }
    [[nodiscard]] const std::map<uint32_t,
        std::vector<TileAnimationFrame>>& animations() const noexcept {
        return _state.animations;
    }

    [[nodiscard]] const Snapshot& snapshot() const noexcept { return _state; }
    void restore(const Snapshot& snapshot, bool dirty = true);
    void setDirty(bool dirty) noexcept { _dirty = dirty; }

private:
    [[nodiscard]] size_t indexOf(uint32_t col, uint32_t row) const noexcept;
    static bool validDimensions(uint32_t cols, uint32_t rows,
                                uint32_t tileWidth,
                                uint32_t tileHeight) noexcept;

    std::string _path;
    Snapshot _state;
    bool _dirty = false;
};

} // namespace ayt::ay2d::editor
