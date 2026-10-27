add_library(AY2DRenderBridge STATIC src/Presentation2D.cpp)
target_include_directories(AY2DRenderBridge PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(AY2DRenderBridge PUBLIC AY2D AYRenderer)
target_compile_features(AY2DRenderBridge PUBLIC cxx_std_23)

# Optional published-puppet CPU→GPU residency handoff. This keeps AYResource
# outside the ordinary AY2DRenderBridge target.
if(TARGET AY2DPuppetResources)
    add_library(AY2DPuppetGpu STATIC src/PuppetTextureResidency2D.cpp)
    target_include_directories(AY2DPuppetGpu PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(AY2DPuppetGpu PUBLIC AY2DPuppetResources AYRenderer)
    target_compile_features(AY2DPuppetGpu PUBLIC cxx_std_23)
endif()

if(TARGET AY2DSpriteClipResources)
    add_library(AY2DSpriteClipGpu STATIC
        src/SpriteClipTextureResidency2D.cpp
        src/SpriteClipAlphaQuery2D.cpp)
    target_include_directories(AY2DSpriteClipGpu PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(AY2DSpriteClipGpu PUBLIC AY2DSpriteClipResources AYRenderer)
    target_compile_features(AY2DSpriteClipGpu PUBLIC cxx_std_23)
endif()

if(BUILD_TESTING)
    add_executable(AY2D_RenderBridgeTests unittest/Test_Presentation2D.cpp)
    target_link_libraries(AY2D_RenderBridgeTests PRIVATE AY2DRenderBridge AYTest)
    add_test(NAME AY2D_RenderBridgeTests COMMAND AY2D_RenderBridgeTests)
endif()

if(BUILD_TESTING AND TARGET AY2DPuppetGpu)
    add_executable(AY2D_PuppetGpuTests unittest/Test_PuppetTextureResidency2D.cpp)
    target_link_libraries(AY2D_PuppetGpuTests PRIVATE AY2DPuppetGpu AYTest)
    add_test(NAME AY2D_PuppetGpuTests COMMAND AY2D_PuppetGpuTests)
endif()

if(BUILD_TESTING AND TARGET AY2DSpriteClipGpu)
    add_executable(AY2D_SpriteClipGpuTests unittest/Test_SpriteClipTextureResidency2D.cpp)
    target_link_libraries(AY2D_SpriteClipGpuTests PRIVATE AY2DSpriteClipGpu AYTest)
    add_test(NAME AY2D_SpriteClipGpuTests COMMAND AY2D_SpriteClipGpuTests)
endif()
