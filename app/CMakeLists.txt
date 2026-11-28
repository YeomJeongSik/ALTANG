add_executable(altang_player ../ALTANG_proj/ALTANG_proj.cpp Application.cpp)
target_link_libraries(altang_player PRIVATE altang_platform altang_renderer)
# A and B stay independent before the stage-13 merge. The same app uses A's
# real module automatically in the combined checkout; no game source is copied here.
if(TARGET altang_game)
    target_link_libraries(altang_player PRIVATE altang_game)
    target_compile_definitions(altang_player PRIVATE ALTANG_HAS_GAME=1)
else()
    target_compile_definitions(altang_player PRIVATE ALTANG_HAS_GAME=0)
endif()
set_target_properties(altang_player PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
if(BUILD_TESTING)
    add_test(NAME native_window_smoke COMMAND altang_player --smoke-test)
    set_tests_properties(native_window_smoke PROPERTIES TIMEOUT 20 RUN_SERIAL TRUE
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
endif()
