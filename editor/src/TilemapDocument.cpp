#include <AY2DEditor/TilemapDocument.h>

#include <AYIO/File.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <limits>
#include <queue>
#include <utility>

namespace ayt::ay2d::editor {
namespace {

void setError(std::string* error, const std::string& message)
{
    if (error != nullptr) {
        *error = message;
    }
}

std::string documentName(const std::string& path)
{
    std::string name = std::filesystem::path(path).filename().string();
    for (int i = 0; i < 2; ++i) {
        const size_t dot = name.find_last_of('.');
        if (dot == std::string::npos) {
            break;
        }
        name.resize(dot);
    }
    return name;
}

} // namespace

bool TilemapDocument::validDimensions(uint32_t cols, uint32_t rows,
                                      uint32_t tileWidth,
                                      uint32_t tileHeight) noexcept
{
    const uint64_t count = static_cast<uint64_t>(cols) * rows;
    return cols > 0u && rows > 0u && tileWidth > 0u && tileHeight > 0u
        && count <= (std::numeric_limits<uint32_t>::max)();
}

size_t TilemapDocument::indexOf(uint32_t col, uint32_t row) const noexcept
{
    return static_cast<size_t>(row) * _state.cols + col;
}

bool TilemapDocument::create(uint32_t cols, uint32_t rows,
                             uint32_t tileWidth, uint32_t tileHeight,
                             uint32_t defaultTileId)
{
    if (!validDimensions(cols, rows, tileWidth, tileHeight)) {
        return false;
    }
    _path.clear();
    _state = {};
    _state.cols = cols;
    _state.rows = rows;
    _state.tileWidth = tileWidth;
    _state.tileHeight = tileHeight;
    _state.defaultTileId = defaultTileId;
    _state.tiles.assign(static_cast<size_t>(cols) * rows, defaultTileId);
    _dirty = true;
    return true;
}

bool TilemapDocument::resize(uint32_t cols, uint32_t rows,
                             uint32_t tileWidth, uint32_t tileHeight,
                             uint32_t defaultTileId)
{
    if (!validDimensions(cols, rows, tileWidth, tileHeight)) {
        return false;
    }
    Snapshot next = _state;
    next.cols = cols;
    next.rows = rows;
    next.tileWidth = tileWidth;
    next.tileHeight = tileHeight;
    next.defaultTileId = defaultTileId;
    next.tiles.assign(static_cast<size_t>(cols) * rows, defaultTileId);
    const uint32_t copyCols = std::min(cols, _state.cols);
    const uint32_t copyRows = std::min(rows, _state.rows);
    for (uint32_t row = 0; row < copyRows; ++row) {
        for (uint32_t col = 0; col < copyCols; ++col) {
            next.tiles[static_cast<size_t>(row) * cols + col] =
                _state.tiles[indexOf(col, row)];
        }
    }
    if (next == _state) {
        return true;
    }
    _state = std::move(next);
    _dirty = true;
    return true;
}

uint32_t TilemapDocument::tileAt(uint32_t col, uint32_t row) const noexcept
{
    if (col >= _state.cols || row >= _state.rows) {
        return _state.defaultTileId;
    }
    return _state.tiles[indexOf(col, row)];
}

bool TilemapDocument::paint(uint32_t col, uint32_t row,
                            uint32_t tileId) noexcept
{
    if (col >= _state.cols || row >= _state.rows) {
        return false;
    }
    uint32_t& current = _state.tiles[indexOf(col, row)];
    if (current == tileId) {
        return true;
    }
    current = tileId;
    _dirty = true;
    return true;
}

uint32_t TilemapDocument::floodFill(uint32_t col, uint32_t row,
                                    uint32_t tileId)
{
    if (col >= _state.cols || row >= _state.rows) {
        return 0u;
    }
    const uint32_t replaced = tileAt(col, row);
    if (replaced == tileId) {
        return 0u;
    }
    std::queue<std::pair<uint32_t, uint32_t>> pending;
    pending.push({col, row});
    uint32_t changed = 0u;
    while (!pending.empty()) {
        const auto [x, y] = pending.front();
        pending.pop();
        if (x >= _state.cols || y >= _state.rows
            || tileAt(x, y) != replaced) {
            continue;
        }
        _state.tiles[indexOf(x, y)] = tileId;
        ++changed;
        if (x > 0u) pending.push({x - 1u, y});
        if (x + 1u < _state.cols) pending.push({x + 1u, y});
        if (y > 0u) pending.push({x, y - 1u});
        if (y + 1u < _state.rows) pending.push({x, y + 1u});
    }
    _dirty = _dirty || changed > 0u;
    return changed;
}

bool TilemapDocument::setCollisionFlags(uint32_t tileId, uint32_t flags)
{
    const uint32_t previous = collisionFlagsFor(tileId);
    if (previous == flags) {
        return false;
    }
    if (flags == 0u) {
        _state.collisionFlags.erase(tileId);
    } else {
        _state.collisionFlags[tileId] = flags;
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::setAnimation(
    uint32_t sourceTileId, std::vector<TileAnimationFrame> frames)
{
    const auto it = _state.animations.find(sourceTileId);
    if (frames.empty()) {
        if (it == _state.animations.end()) {
            return false;
        }
        _state.animations.erase(it);
    } else {
        if (it != _state.animations.end() && it->second == frames) {
            return false;
        }
        _state.animations[sourceTileId] = std::move(frames);
    }
    _dirty = true;
    return true;
}

uint32_t TilemapDocument::collisionFlagsFor(uint32_t tileId) const noexcept
{
    const auto it = _state.collisionFlags.find(tileId);
    return it == _state.collisionFlags.end() ? 0u : it->second;
}

void TilemapDocument::restore(const Snapshot& snapshot, bool dirty)
{
    _state = snapshot;
    _dirty = dirty;
}

bool TilemapDocument::load(const std::string& path, std::string* error)
{
    ayt::io::File file(path, ayt::io::File::Mode::Read);
    if (!file.isOpen()) {
        setError(error, "Could not open tilemap document.");
        return false;
    }
    std::string source(file.size(), '\0');
    if (!source.empty()
        && file.read(source.data(), source.size()) != source.size()) {
        setError(error, "Could not read tilemap document.");
        return false;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(source);
        TilemapDocument loaded;
        if (!loaded.create(root.at("cols").get<uint32_t>(),
                           root.at("rows").get<uint32_t>(),
                           root.at("tileWidth").get<uint32_t>(),
                           root.at("tileHeight").get<uint32_t>(),
                           root.value("defaultTileId", 0u))) {
            setError(error, "Tilemap dimensions are invalid.");
            return false;
        }
        if (root.contains("tiles")) {
            const auto& tiles = root.at("tiles");
            if (!tiles.is_array() || tiles.size() > loaded._state.tiles.size()) {
                setError(error, "Tile array exceeds the declared grid.");
                return false;
            }
            for (size_t i = 0; i < tiles.size(); ++i) {
                loaded._state.tiles[i] = tiles[i].get<uint32_t>();
            }
        }
        for (const auto& entry : root.value(
                 "collisionFlags", nlohmann::json::array())) {
            loaded._state.collisionFlags[
                entry.at("tileId").get<uint32_t>()]
                = entry.at("flags").get<uint32_t>();
        }
        for (const auto& entry : root.value(
                 "animations", nlohmann::json::array())) {
            std::vector<TileAnimationFrame> frames;
            for (const auto& frame : entry.at("frames")) {
                frames.push_back({frame.at("tileId").get<uint32_t>(),
                                  frame.at("durationMs").get<uint32_t>()});
            }
            if (!frames.empty()) {
                loaded._state.animations[
                    entry.at("sourceTileId").get<uint32_t>()]
                    = std::move(frames);
            }
        }
        loaded._path = path;
        loaded._dirty = false;
        *this = std::move(loaded);
        if (error != nullptr) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        setError(error, ex.what());
        return false;
    }
}

bool TilemapDocument::save(const std::string& path, std::string* error)
{
    const std::string destination = path.empty() ? _path : path;
    if (destination.empty() || _state.cols == 0u || _state.rows == 0u) {
        setError(error, "Tilemap document has no destination or grid.");
        return false;
    }
    nlohmann::json root;
    root["name"] = documentName(destination);
    root["cols"] = _state.cols;
    root["rows"] = _state.rows;
    root["tileWidth"] = _state.tileWidth;
    root["tileHeight"] = _state.tileHeight;
    root["defaultTileId"] = _state.defaultTileId;
    root["mode"] = "wide32";
    root["tiles"] = _state.tiles;
    root["collisionFlags"] = nlohmann::json::array();
    for (const auto& [tileId, flags] : _state.collisionFlags) {
        root["collisionFlags"].push_back(
            {{"tileId", tileId}, {"flags", flags}});
    }
    root["animations"] = nlohmann::json::array();
    for (const auto& [sourceTileId, frames] : _state.animations) {
        nlohmann::json entry;
        entry["sourceTileId"] = sourceTileId;
        entry["frames"] = nlohmann::json::array();
        for (const TileAnimationFrame& frame : frames) {
            entry["frames"].push_back(
                {{"tileId", frame.tileId}, {"durationMs", frame.durationMs}});
        }
        root["animations"].push_back(std::move(entry));
    }
    const std::string serialized = root.dump(2) + "\n";
    if (!ayt::io::File::atomicWrite(destination, serialized.data(),
                                    serialized.size())) {
        setError(error, "Atomic tilemap save failed.");
        return false;
    }
    _path = destination;
    _dirty = false;
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

} // namespace ayt::ay2d::editor
