add_executable(altang_player ../ALTANG_proj/main.cpp Application.cpp BaselineBattle.cpp Campaign.cpp WebPlayer.cpp)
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
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/editor/resources" "$<TARGET_FILE_DIR:altang_player>/resources"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/editor/resources" "${CMAKE_BINARY_DIR}/resources"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:altang_player>/resources/examples" "${CMAKE_BINARY_DIR}/resources/examples"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PROJECT_SOURCE_DIR}/reference/web/fixtures/enhanced/provided-static-7400.fbx" "$<TARGET_FILE_DIR:altang_player>/resources/examples/provided-static-7400.fbx"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PROJECT_SOURCE_DIR}/reference/web/fixtures/enhanced/provided-static-7400.fbx" "${CMAKE_BINARY_DIR}/resources/examples/provided-static-7400.fbx")
add_dependencies(altang_player altang_baseline_resources)
if(BUILD_TESTING)
    add_test(NAME baseline_render COMMAND altang_player --baseline-test)
    set_tests_properties(baseline_render PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

target_include_directories(altang_player PRIVATE "${PROJECT_SOURCE_DIR}/editor/third_party/webview2")
target_link_libraries(altang_player PRIVATE "${PROJECT_SOURCE_DIR}/editor/third_party/webview2/WebView2LoaderStatic.lib" ole32 oleaut32 user32 gdi32 shlwapi version)
set_target_properties(altang_player PROPERTIES WIN32_EXECUTABLE TRUE)
target_link_options(altang_player PRIVATE /ENTRY:mainCRTStartup)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
file(GLOB altang_ui_modules CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/editor/resources/ui/modules/*")
list(APPEND altang_ui_modules "${PROJECT_SOURCE_DIR}/editor/assets/stone-materials.json" "${PROJECT_SOURCE_DIR}/editor/resources/ui/native-surface.js")
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/generated/ui/native.html"
    BYPRODUCTS "${CMAKE_BINARY_DIR}/generated/ui/native-default-project.js" "${CMAKE_BINARY_DIR}/generated/ui/native-export-source.json" "${CMAKE_BINARY_DIR}/generated/ui/native-pretendard.woff" "${CMAKE_BINARY_DIR}/generated/ui/native-fbx-worker.js" "${CMAKE_BINARY_DIR}/generated/ui/native-hdri-worker.js"
    COMMAND ${Python3_EXECUTABLE} -B "${PROJECT_SOURCE_DIR}/editor/tools/build_play_ui.py"
        --source "${PROJECT_SOURCE_DIR}/reference/web/prototype.html" --output "${CMAKE_BINARY_DIR}/generated/ui/native.html"
    DEPENDS "${PROJECT_SOURCE_DIR}/vfx/FireIgnition.js" "${PROJECT_SOURCE_DIR}/editor/resources/ui/native-startup.js" ${altang_ui_modules} "${PROJECT_SOURCE_DIR}/editor/tools/build_play_ui.py" "${PROJECT_SOURCE_DIR}/editor/tools/patch_native_render.py" "${PROJECT_SOURCE_DIR}/editor/tools/patch_scene_bindings.py" "${PROJECT_SOURCE_DIR}/editor/tools/patch_runtime.py" "${PROJECT_SOURCE_DIR}/editor/tools/patch_play_shell.py" "${PROJECT_SOURCE_DIR}/editor/resources/ui/native-rig-runtime.js" "${PROJECT_SOURCE_DIR}/editor/resources/ui/native-code-recovery.txt" "${PROJECT_SOURCE_DIR}/reference/web/prototype.html"
    VERBATIM)
add_custom_target(altang_web_resources
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/generated/ui" "$<TARGET_FILE_DIR:altang_player>/resources/ui"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/generated/ui" "${CMAKE_BINARY_DIR}/resources/ui"
    DEPENDS "${CMAKE_BINARY_DIR}/generated/ui/native.html")
add_dependencies(altang_web_resources altang_baseline_resources)
add_dependencies(altang_player altang_web_resources)
if(BUILD_TESTING)
    if(TARGET altang_game)
        add_executable(altang_campaign_replay tests/CampaignReplay.cpp Campaign.cpp)
        target_link_libraries(altang_campaign_replay PRIVATE altang_game altang_core)
        add_test(NAME campaign_replay COMMAND altang_campaign_replay "${PROJECT_SOURCE_DIR}/editor/resources")
    endif()
    add_test(NAME web_startup COMMAND altang_player --startup-check)
    set_tests_properties(web_startup PROPERTIES TIMEOUT 75 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
    add_test(NAME web_play_ui COMMAND altang_player --web-ui-test)
    set_tests_properties(web_play_ui PROPERTIES TIMEOUT 75 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

target_compile_definitions(altang_player PRIVATE UNICODE _UNICODE)

target_sources(altang_player PRIVATE "${PROJECT_SOURCE_DIR}/platform/InputRouter.cpp")

target_sources(altang_player PRIVATE BattlePresentation.cpp)

target_sources(altang_player PRIVATE BattleEffects.cpp)

add_library(altang_project STATIC "${PROJECT_SOURCE_DIR}/editor/project/ProjectStore.cpp")
target_include_directories(altang_project PUBLIC "${PROJECT_SOURCE_DIR}/editor/project")
target_link_libraries(altang_project PUBLIC altang_asset_schema altang_core altang_build_options)
target_link_libraries(altang_player PRIVATE altang_project comdlg32)
