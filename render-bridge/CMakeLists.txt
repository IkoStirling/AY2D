add_library(AY2DRenderBridge STATIC src/Presentation2D.cpp)
target_include_directories(AY2DRenderBridge PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(AY2DRenderBridge PUBLIC AY2D AYRenderer)
target_compile_features(AY2DRenderBridge PUBLIC cxx_std_23)

if(BUILD_TESTING)
    add_executable(AY2D_RenderBridgeTests unittest/Test_Presentation2D.cpp)
    target_link_libraries(AY2D_RenderBridgeTests PRIVATE AY2DRenderBridge AYTest)
    add_test(NAME AY2D_RenderBridgeTests COMMAND AY2D_RenderBridgeTests)
endif()
