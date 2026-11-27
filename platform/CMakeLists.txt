add_library(altang_platform STATIC Window.cpp)
target_include_directories(altang_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(altang_platform PUBLIC altang_build_options PRIVATE glfw)
target_compile_definitions(altang_platform PRIVATE GLFW_INCLUDE_NONE)
