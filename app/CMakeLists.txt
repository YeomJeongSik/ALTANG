add_executable(altang_player ../ALTANG_proj/main.cpp Application.cpp BaselineBattle.cpp)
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

add_custom_target(altang_baseline_resources
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/native/resources" "$<TARGET_FILE_DIR:altang_player>/resources"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/native/resources" "${CMAKE_BINARY_DIR}/resources"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:altang_player>/resources/examples" "${CMAKE_BINARY_DIR}/resources/examples"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PROJECT_SOURCE_DIR}/reference/web/fixtures/enhanced/provided-static-7400.fbx" "$<TARGET_FILE_DIR:altang_player>/resources/examples/provided-static-7400.fbx"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PROJECT_SOURCE_DIR}/reference/web/fixtures/enhanced/provided-static-7400.fbx" "${CMAKE_BINARY_DIR}/resources/examples/provided-static-7400.fbx")
add_dependencies(altang_player altang_baseline_resources)
if(BUILD_TESTING)
    add_test(NAME baseline_render COMMAND altang_player --baseline-test)
    set_tests_properties(baseline_render PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
