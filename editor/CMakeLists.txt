set(AY2D_EDITOR_CORE AY2DEditorCore)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

add_library(${AY2D_EDITOR_CORE} STATIC
    src/ParametricSpriteDocument2D.cpp
    src/ParametricSpritePackage2D.cpp
    src/ActionClipDocument2D.cpp
    src/RoomAssemblyDocument2D.cpp
    src/RoomAssemblyCook2D.cpp
    src/RoomAssemblyCookTree2D.cpp
    src/RoomAssemblyConverter2D.cpp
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
    AYAssetFormat
    AYResource
    AYStorage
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

# Explicit optional adapter: games may register authored room recipes with
# ResourceManager without pulling AYResource into the CPU AY2D core.
add_library(AY2DRoomResources STATIC src/RoomAssemblyResource2D.cpp)
target_include_directories(AY2DRoomResources PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(AY2DRoomResources PUBLIC
    AY2DEditorCore AYResource AYAssetFormat)
if(TARGET AYResourceImport)
    target_link_libraries(AYResourceImport PRIVATE AY2DEditorCore)
    target_compile_definitions(AYResourceImport PRIVATE AY_RESOURCE_HAS_ROOMS=1)
    target_compile_definitions(AYResource PRIVATE AY_RESOURCE_HAS_ROOMS=1)
    if(TARGET AYProjectBuild)
        target_link_libraries(AYProjectBuild PRIVATE AY2DEditorCore)
        target_compile_definitions(AYProjectBuild PRIVATE AY_RESOURCE_HAS_ROOMS=1)
        target_compile_definitions(AYProjectBuild PRIVATE AY_RESOURCE_HAS_PUPPET=1)
    endif()
    if(TARGET AYResourceCook)
        target_link_libraries(AYResourceCook PRIVATE AY2DEditorCore)
        target_compile_definitions(AYResourceCook PRIVATE AY_RESOURCE_HAS_ROOMS=1)
    endif()
    if(TARGET AYResource_Tests)
        target_link_libraries(AYResource_Tests PRIVATE AY2DEditorCore)
        target_compile_definitions(AYResource_Tests PRIVATE AY_RESOURCE_HAS_ROOMS=1)
        target_compile_definitions(AYResource_Tests PRIVATE AY_RESOURCE_HAS_PUPPET=1)
    endif()
endif()
if(MSVC)
    target_compile_options(AY2DRoomResources PRIVATE /W4 /Zc:__cplusplus)
    target_compile_definitions(AY2DRoomResources PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(AY2DRoomResources PRIVATE -Wall -Wextra -Wpedantic)
endif()
