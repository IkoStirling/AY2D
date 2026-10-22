#pragma once

#include <string>
#include <vector>

namespace ayt::ay2d::editor {

// Private standalone-tool command line; args exclude the executable path.
struct TilemapEditorStartup {
    std::wstring documentPath;
    std::wstring error;
};

inline TilemapEditorStartup parseTilemapEditorStartup(
    const std::vector<std::wstring>& args)
{
    if (args.empty()) return {};
    if (args.size() == 1u && !args[0].empty()
        && args[0].front() != L'-') {
        return {args[0], {}};
    }
    if (args.size() == 2u && args[0] == L"--open"
        && !args[1].empty() && args[1].front() != L'-') {
        return {args[1], {}};
    }
    return {{}, L"Usage: AY2D_Editor.exe [--open] <tilemap.aytilemap.json>"};
}

} // namespace ayt::ay2d::editor
