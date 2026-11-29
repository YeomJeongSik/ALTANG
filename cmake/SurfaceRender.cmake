add_library(altang_asset_schema STATIC "${PROJECT_SOURCE_DIR}/native/project/WebSchema.cpp")
target_include_directories(altang_asset_schema PUBLIC "${PROJECT_SOURCE_DIR}/native/project")
target_link_libraries(altang_asset_schema PUBLIC altang_core altang_build_options)
target_sources(altang_renderer PRIVATE SurfaceRenderer.cpp ShaderReflection.cpp SurfaceMaterial.cpp RenderMath.cpp "${PROJECT_SOURCE_DIR}/native/material/GraphCompiler.cpp")
target_include_directories(altang_renderer PUBLIC "${PROJECT_SOURCE_DIR}/native/material")
target_link_libraries(altang_renderer PUBLIC altang_asset_schema)

target_sources(altang_renderer PRIVATE Effects.cpp)
