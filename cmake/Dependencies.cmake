include(FetchContent)
find_package(OpenGL REQUIRED)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw
    URL https://codeload.github.com/glfw/glfw/zip/refs/tags/3.4
    URL_HASH SHA256=a133ddc3d3c66143eba9035621db8e0bcf34dba1ee9514a9e23e96afd39fd57a
)
FetchContent_Declare(glew
    URL https://github.com/nigels-com/glew/releases/download/glew-2.2.0/glew-2.2.0.tgz
    URL_HASH SHA256=d4fc82893cfb00109578d0a1a2337fb8ca335b3ceccf97b97e5cc7f08e4353e1
)
FetchContent_MakeAvailable(glfw glew)

add_library(altang_glew STATIC "${glew_SOURCE_DIR}/src/glew.c")
target_include_directories(altang_glew SYSTEM PUBLIC "${glew_SOURCE_DIR}/include")
target_compile_definitions(altang_glew PUBLIC GLEW_STATIC)
target_link_libraries(altang_glew PUBLIC OpenGL::GL)

if(MSVC)
    target_compile_options(glfw PRIVATE /utf-8)
    target_compile_options(altang_glew PRIVATE /utf-8)
endif()
