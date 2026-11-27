add_library(altang_renderer STATIC RenderDevice.cpp)
target_include_directories(altang_renderer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(altang_renderer PUBLIC altang_build_options PRIVATE altang_glew)
