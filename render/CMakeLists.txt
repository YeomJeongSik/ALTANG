add_library(altang_renderer STATIC RenderDevice.cpp BaselineScene.cpp)
target_include_directories(altang_renderer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(altang_renderer PUBLIC altang_build_options altang_model PRIVATE altang_glew)

include("${PROJECT_SOURCE_DIR}/cmake/SurfaceRender.cmake")

include("${PROJECT_SOURCE_DIR}/cmake/Environment.cmake")
target_sources(altang_renderer PRIVATE Game2D.cpp NativeText2D.cpp)
target_link_libraries(altang_renderer PRIVATE dwrite windowscodecs ole32)
