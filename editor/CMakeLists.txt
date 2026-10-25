set(AY2D_EDITOR_CORE AY2DEditorCore)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

add_library(${AY2D_EDITOR_CORE} STATIC
    src/ActionClipDocument2D.cpp
    src/RoomAssemblyDocument2D.cpp
    src/SpriteAnimationAuthoringModel.cpp
    src/TileAtlasImportModel.cpp
    src/TilemapDocument.cpp
    src/TilemapEditorModel.cpp
    src/TiledMapExchange.cpp
    src/Viewport2DModel.cpp
)

target_include_directories(${AY2D_EDITOR_CORE} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include
)

target_link_libraries(${AY2D_EDITOR_CORE} PUBLIC
    AY2D
    AYMath
    PRIVATE
    AYIO
    nlohmann_json::nlohmann_json
    pugixml::pugixml
    ZLIB::ZLIB
)

if(MSVC)
    target_compile_options(${AY2D_EDITOR_CORE} PRIVATE /W4 /Zc:__cplusplus)
    target_compile_definitions(${AY2D_EDITOR_CORE} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
else()
    target_compile_options(${AY2D_EDITOR_CORE} PRIVATE -Wall -Wextra -Wpedantic)
endif()
