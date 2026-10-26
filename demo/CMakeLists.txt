# AY2D/demo/CMakeLists.txt — CM-4 (2026-08-11): standalone 2D demo exe.
#
# Two integration paths in one window (key 1/2 to switch):
#   1 = ECS main line  — AYEntity 2D components + 刀 2 systems
#       (TilemapComponent / SpriteComponent / OrthoCameraComponent +
#       OrthoCameraUpdateSystem(405) / TilemapRenderSystem(510) /
#       SpriteRenderSystem(510)); bootstrapModule() wires all five.
#   2 = direct AY2D line — ayt::ay2d::World2D + std::vector<ayt::ay2d::Sprite>
#       -> buildSpriteScene -> SpriteDrawCmd -> DrawItem translation,
#       plus tile draws via the real ayt::ay2d::tileUV / cellToWorld;
#       the demo is the ONLY layer allowed to hold AY2D data and
#       translate it into DrawItem (it links both AY2D and AYRenderer).
#
# CMake skeleton mirrors AYRenderer/demo/CMakeLists.txt line for line
# (centralized AYShader bgfx discovery + shaderc hints + user32/gdi32).
# Missing any shaderc hint means runtime shader-compile failure that is
# much harder to diagnose than a build error — do not diverge.

set(AY_SHADER_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../AYShader")

# Small console encounter for the fixed-step action contract. Rules and
# health are intentionally demo-owned; AY2D emits action intent and hits.
add_executable(AY2D_ActionArena AY2DActionArena.cpp)
target_link_libraries(AY2D_ActionArena PRIVATE AY2D)

add_executable(AY2D_RoomWalk AY2DRoomWalk.cpp)
target_link_libraries(AY2D_RoomWalk PRIVATE AY2D AY2DRoomResources)

add_executable(AY2D_RoomCook AY2DRoomCook.cpp)
target_link_libraries(AY2D_RoomCook PRIVATE AY2DEditorCore AYAssetFormat)

add_executable(AY2D_RoomCookTree AY2DRoomCookTree.cpp)
target_link_libraries(AY2D_RoomCookTree PRIVATE AY2DEditorCore AYAssetFormat)

add_executable(AY2D_PuppetPack AY2DPuppetPack.cpp)
target_link_libraries(AY2D_PuppetPack PRIVATE AY2DEditorCore)

add_executable(AY2D_FacilitySignals AY2DFacilitySignals.cpp)
target_link_libraries(AY2D_FacilitySignals PRIVATE AY2D)
if(BUILD_TESTING)
    add_test(NAME AY2D_FacilitySignalsSmoke COMMAND AY2D_FacilitySignals)
endif()

set(AY_RESOURCE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../AYResource")
include("${AY_SHADER_ROOT}/cmake/AYBgfx.cmake")
find_package(nlohmann_json CONFIG REQUIRED)

add_executable(AY2D_EngineDemo AY2DEngineDemo.cpp)

target_link_libraries(AY2D_EngineDemo PRIVATE
    AY2D
    AYRenderer
    AYEntity
    AYGameLoop
    AYResource
)

target_include_directories(AY2D_EngineDemo PRIVATE
    ${AY_RESOURCE_ROOT}/include/assetsImpl
    ${AY_RESOURCE_ROOT}/interface
    ${AY_RESOURCE_ROOT}/interface/assetsDefs
)

if(WIN32)
    target_link_libraries(AY2D_EngineDemo PRIVATE user32 gdi32)
endif()

target_compile_definitions(AY2D_EngineDemo PRIVATE
    AY_SHADER_SHADERC_HINT="${AY_SHADER_SHADERC_PATH}"
    AY_SHADER_BGFX_COMMON_HINT="${AY_SHADER_BGFX_COMMON_DIR}"
    AY_SHADER_BGFX_SRC_HINT="${AY_SHADER_BGFX_SRC_DIR}"
)

# Functional-first standalone tilemap authoring tool. It deliberately does not
# link AYEditor; AY2DEditorCore and TilemapEditorSession are the later embed
# seam, following AYUI_LayoutEditor/AudioEditor's standalone-first pattern.
add_executable(AY2D_Editor WIN32
    editor/AY2D_Editor.cpp
    editor/TilemapEditorStartup.h
    editor/TilemapCanvas.h
    editor/TilemapCanvas.cpp
    editor/TileAtlasImportPreview.h
    editor/TileAtlasImportPreview.cpp
    editor/TileAtlasPicker.h
    editor/TileAtlasPicker.cpp
    editor/TilemapVisuals.h
    editor/TilemapEditorSession.h
    editor/TilemapEditorSession.cpp
    editor/TilemapEditorSessionAssets.cpp
)

target_include_directories(AY2D_Editor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/editor
)

target_link_libraries(AY2D_Editor PRIVATE
    AY2DEditorCore
    AY2D
    AYUI
    AYRenderer
    AYDevice
    nlohmann_json::nlohmann_json
)

if(WIN32)
    target_link_libraries(AY2D_Editor PRIVATE user32 gdi32 comdlg32 shell32)
endif()

if(MSVC)
    target_compile_options(AY2D_Editor PRIVATE /Zc:__cplusplus /Zc:preprocessor)
    target_compile_definitions(AY2D_Editor PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

target_compile_definitions(AY2D_Editor PRIVATE
    AY_SHADER_SHADERC_HINT="${AY_SHADER_SHADERC_PATH}"
    AY_SHADER_BGFX_COMMON_HINT="${AY_SHADER_BGFX_COMMON_DIR}"
    AY_SHADER_BGFX_SRC_HINT="${AY_SHADER_BGFX_SRC_DIR}"
)

add_custom_command(TARGET AY2D_Editor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/editor/assets
        $<TARGET_FILE_DIR:AY2D_Editor>/assets
    COMMENT "Copy AY2D Editor assets next to AY2D_Editor"
)
