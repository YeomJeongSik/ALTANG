add_library(altang_game STATIC Alkkagi.cpp)
target_include_directories(altang_game PUBLIC "${PROJECT_SOURCE_DIR}")
target_link_libraries(altang_game PRIVATE altang_build_options)
