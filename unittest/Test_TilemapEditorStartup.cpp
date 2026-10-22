#include <AYTest.h>

#include "../demo/editor/TilemapEditorStartup.h"

using ayt::ay2d::editor::parseTilemapEditorStartup;

TEST_SUITE(TilemapEditorStartupSuite)

TEST_CASE(EmptyArgumentsOpenBlankEditor)
{
    const auto startup = parseTilemapEditorStartup({});
    CHECK_TRUE(startup.documentPath.empty());
    CHECK_TRUE(startup.error.empty());
}

TEST_CASE(PositionalAndExplicitPathsKeepSpacesAndUnicode)
{
    const std::wstring path = L"C:\\地图素材\\Harbor Scene.aytilemap.json";
    const auto positional = parseTilemapEditorStartup({path});
    const auto explicitOpen = parseTilemapEditorStartup({L"--open", path});
    CHECK_TRUE(positional.error.empty());
    CHECK_TRUE(explicitOpen.error.empty());
    CHECK_TRUE(positional.documentPath == path);
    CHECK_TRUE(explicitOpen.documentPath == path);
}

TEST_CASE(MissingOrExtraArgumentsDoNotSelectAnUnintendedPath)
{
    for (const auto& arguments : {
             std::vector<std::wstring>{L"--open"},
             std::vector<std::wstring>{L"--open", L""},
             std::vector<std::wstring>{L"--unknown", L"map.tls"},
             std::vector<std::wstring>{L"map.tls", L"other.tls"}}) {
        const auto startup = parseTilemapEditorStartup(arguments);
        CHECK_TRUE(startup.documentPath.empty());
        CHECK_FALSE(startup.error.empty());
    }
}

TEST_SUITE_END
