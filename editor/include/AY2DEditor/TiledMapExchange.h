#pragma once

#include <AY2DEditor/TilemapDocument.h>

#include <string>
#include <vector>

namespace ayt::ay2d::editor {

struct TiledMapExchangeReport {
    std::vector<std::string> warnings;
};

bool importTiledMapDocument(const std::string& path,
                            TilemapDocument& destination,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

bool exportTiledMapDocument(const TilemapDocument& source,
                            const std::string& path,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

} // namespace ayt::ay2d::editor
