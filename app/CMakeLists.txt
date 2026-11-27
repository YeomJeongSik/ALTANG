add_executable(altang_player ../ALTANG_proj/ALTANG_proj.cpp Application.cpp)
target_link_libraries(altang_player PRIVATE altang_platform altang_renderer)
set_target_properties(altang_player PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
if(BUILD_TESTING)
    add_test(NAME native_window_smoke COMMAND altang_player --smoke-test)
    set_tests_properties(native_window_smoke PROPERTIES TIMEOUT 20 RUN_SERIAL TRUE
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
endif()
