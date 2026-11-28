add_library(altang_game STATIC Alkkagi.cpp BattleProgression.cpp BattleMaterials.cpp)
target_include_directories(altang_game PUBLIC "${PROJECT_SOURCE_DIR}")
target_link_libraries(altang_game PRIVATE altang_build_options)


if(BUILD_TESTING)
    add_executable(altang_first_battle_replay tests/FirstBattleReplay.cpp)
    target_link_libraries(altang_first_battle_replay PRIVATE altang_game altang_build_options)
    add_test(NAME alkkagi_first_battle_replay COMMAND altang_first_battle_replay)

    add_executable(altang_battle_round_replay tests/BattleRoundReplay.cpp)
    target_link_libraries(altang_battle_round_replay PRIVATE altang_game altang_build_options)
    add_test(NAME alkkagi_battle_round_replay COMMAND altang_battle_round_replay)

    add_executable(altang_battle_command_replay tests/BattleCommandReplay.cpp)
    target_link_libraries(altang_battle_command_replay PRIVATE altang_game altang_build_options)
    add_test(NAME alkkagi_battle_command_replay COMMAND altang_battle_command_replay)

    add_executable(altang_battle_progression_replay tests/BattleProgressionReplay.cpp)
    target_link_libraries(altang_battle_progression_replay PRIVATE altang_game altang_build_options)
    add_test(NAME alkkagi_battle_progression_replay COMMAND altang_battle_progression_replay)
endif()
