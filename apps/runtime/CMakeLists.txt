# Compile production gameplay and presentation directly; only ESP-NOW hardware is replaced.
file(GLOB_RECURSE handheld_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/*.cpp")
list(FILTER handheld_sources EXCLUDE REGEX "/(espnow_transport|game_session|party_registry|combat_rules|dungeontopology|puzzleinstructions|riddles|multiplayer_snapshot|network_protocol)\\.cpp$")
add_library(pfme_handheld_runtime STATIC ${handheld_sources} runtime.cpp no_radio.cpp controller_slots.cpp context_fields.cpp party_runtime.cpp character_saves.cpp native_worlds.cpp native_party.cpp audio_stream.cpp
    ../browser/third_party/adafruit_gfx/Adafruit_GFX.cpp)
target_include_directories(pfme_handheld_runtime PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx "${PROJECT_SOURCE_DIR}/src")
target_compile_definitions(pfme_handheld_runtime PRIVATE ARDUINO=100 PUBLIC PFME_NATIVE_CONTROLLER_CONTEXT=1)
target_compile_features(pfme_handheld_runtime PRIVATE cxx_std_17)
target_link_libraries(pfme_handheld_runtime PUBLIC pfme_portable_leaf)
if(WIN32)
 target_link_libraries(pfme_handheld_runtime PUBLIC bcrypt)
endif()

if(BUILD_TESTING)
 add_executable(pfme_aberration_balance_audit aberration_balance_audit.cpp)
 target_include_directories(pfme_aberration_balance_audit PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_aberration_balance_audit PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_aberration_balance_audit PRIVATE ARDUINO=100)
endif()

if(BUILD_TESTING)
 add_executable(pfme_aberration_counterplay_audit aberration_counterplay_audit.cpp)
 target_include_directories(pfme_aberration_counterplay_audit PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_aberration_counterplay_audit PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_aberration_counterplay_audit PRIVATE ARDUINO=100)
endif()
add_executable(pfme_runtime_probe probe.cpp)
target_include_directories(pfme_runtime_probe PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
target_link_libraries(pfme_runtime_probe PRIVATE pfme_handheld_runtime)
if(BUILD_TESTING)
    add_executable(pfme_elevation_tests elevation_tests.cpp)
    target_include_directories(pfme_elevation_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_elevation_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_elevation_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_elevation COMMAND pfme_elevation_tests)

    add_executable(pfme_elevation_movement_tests elevation_movement_tests.cpp)
    target_include_directories(pfme_elevation_movement_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_elevation_movement_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_elevation_movement_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_elevation_movement COMMAND pfme_elevation_movement_tests)

    add_executable(pfme_elevation_combat_tests elevation_combat_tests.cpp)
    target_include_directories(pfme_elevation_combat_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_elevation_combat_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_elevation_combat_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_elevation_combat COMMAND pfme_elevation_combat_tests)

    add_executable(pfme_forced_movement_tests forced_movement_tests.cpp)
    target_include_directories(pfme_forced_movement_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_forced_movement_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_forced_movement_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_forced_movement COMMAND pfme_forced_movement_tests)

    add_executable(pfme_terrain_gear_tests terrain_gear_tests.cpp)
    target_include_directories(pfme_terrain_gear_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_terrain_gear_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_terrain_gear_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_terrain_gear COMMAND pfme_terrain_gear_tests)

    add_executable(pfme_elevation_generation_tests elevation_generation_tests.cpp)
    target_include_directories(pfme_elevation_generation_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_elevation_generation_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_elevation_generation_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_elevation_generation COMMAND pfme_elevation_generation_tests)

    add_executable(pfme_environment_tests environment_tests.cpp)
    target_include_directories(pfme_environment_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_environment_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_environment_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_environment COMMAND pfme_environment_tests)

    add_executable(pfme_elevation_render_tests elevation_render_tests.cpp)
    target_include_directories(pfme_elevation_render_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_elevation_render_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_elevation_render_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_elevation_render COMMAND pfme_elevation_render_tests)

    add_executable(pfme_dungeon_lighting_tests dungeon_lighting_tests.cpp)
    target_include_directories(pfme_dungeon_lighting_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_dungeon_lighting_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_dungeon_lighting_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_dungeon_lighting COMMAND pfme_dungeon_lighting_tests)

    add_executable(pfme_dungeon_decoration_tests dungeon_decoration_tests.cpp)
    target_include_directories(pfme_dungeon_decoration_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_dungeon_decoration_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_dungeon_decoration_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_dungeon_decoration COMMAND pfme_dungeon_decoration_tests)

    add_executable(pfme_dungeon_art_tests dungeon_art_tests.cpp)
    target_include_directories(pfme_dungeon_art_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_dungeon_art_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_dungeon_art_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_dungeon_art COMMAND pfme_dungeon_art_tests)

    add_executable(pfme_dungeon_stone_tests dungeon_stone_tests.cpp)
    target_include_directories(pfme_dungeon_stone_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_dungeon_stone_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_dungeon_stone_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_dungeon_stone COMMAND pfme_dungeon_stone_tests)

    add_executable(pfme_aberration_depths_tests aberration_depths_tests.cpp)
    target_include_directories(pfme_aberration_depths_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_aberration_depths_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_aberration_depths_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_aberration_depths COMMAND pfme_aberration_depths_tests)

    add_executable(pfme_undead_high_boss_tests undead_high_boss_tests.cpp)
    target_include_directories(pfme_undead_high_boss_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_undead_high_boss_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_undead_high_boss_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_undead_high_bosses COMMAND pfme_undead_high_boss_tests)

    add_executable(pfme_undead_lords_tests undead_lords_tests.cpp)
    target_include_directories(pfme_undead_lords_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_undead_lords_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_undead_lords_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_undead_lords COMMAND pfme_undead_lords_tests)

    add_executable(pfme_supernatural_undead_tests supernatural_undead_tests.cpp)
    target_include_directories(pfme_supernatural_undead_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_supernatural_undead_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_supernatural_undead_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_supernatural_undead COMMAND pfme_supernatural_undead_tests)

    add_executable(pfme_undead_crypt_tests undead_crypt_tests.cpp)
    target_include_directories(pfme_undead_crypt_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_undead_crypt_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_undead_crypt_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_undead_crypts COMMAND pfme_undead_crypt_tests)

    add_executable(pfme_goblinoid_balance_audit goblinoid_balance_audit.cpp)
    target_include_directories(pfme_goblinoid_balance_audit PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_goblinoid_balance_audit PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_goblinoid_balance_audit PRIVATE ARDUINO=100)
    add_executable(pfme_goblinoid_combat_audit goblinoid_combat_audit.cpp)
    target_include_directories(pfme_goblinoid_combat_audit PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_goblinoid_combat_audit PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_goblinoid_combat_audit PRIVATE ARDUINO=100)
    add_test(NAME pfme_goblinoid_combat_audit COMMAND pfme_goblinoid_combat_audit)

    add_executable(pfme_dungeon_theme_tests dungeon_theme_tests.cpp)
    target_include_directories(pfme_dungeon_theme_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_dungeon_theme_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_dungeon_theme_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_dungeon_themes COMMAND pfme_dungeon_theme_tests)
    set_tests_properties(pfme_dungeon_themes PROPERTIES TIMEOUT 60)

    add_executable(pfme_classic_ankheg_tests classic_ankheg_tests.cpp)
    target_include_directories(pfme_classic_ankheg_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_classic_ankheg_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_classic_ankheg_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_classic_ankheg COMMAND pfme_classic_ankheg_tests)

    add_executable(pfme_classic_mimic_tests classic_mimic_tests.cpp)
    target_include_directories(pfme_classic_mimic_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_classic_mimic_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_classic_mimic_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_classic_mimic COMMAND pfme_classic_mimic_tests)

    add_executable(pfme_classic_basilisk_tests classic_basilisk_tests.cpp)
    target_include_directories(pfme_classic_basilisk_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_classic_basilisk_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_classic_basilisk_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_classic_basilisk COMMAND pfme_classic_basilisk_tests)

    add_test(NAME pfme_high_level_party
        COMMAND pfme_multicontroller_tests 2 high-level 42)
    set_tests_properties(pfme_high_level_party PROPERTIES TIMEOUT 60)
    foreach(party_size RANGE 1 4)
        if(party_size EQUAL 1)
            set(legendary_seed 2)
        elseif(party_size EQUAL 2)
            set(legendary_seed 4)
        elseif(party_size EQUAL 3)
            set(legendary_seed 6)
        else()
            set(legendary_seed 6)
        endif()
        add_test(NAME pfme_legendary_party_${party_size}
            COMMAND pfme_multicontroller_tests ${party_size} legendary ${legendary_seed})
        set_tests_properties(pfme_legendary_party_${party_size}
            PROPERTIES TIMEOUT 60)
    endforeach()

    add_executable(pfme_unique_weapon_tests unique_weapon_tests.cpp)
    target_include_directories(pfme_unique_weapon_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_unique_weapon_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_unique_weapon_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_unique_weapons COMMAND pfme_unique_weapon_tests)
    set_tests_properties(pfme_unique_weapons PROPERTIES TIMEOUT 30)

    add_executable(pfme_equipment_foundation_tests equipment_foundation_tests.cpp)
    target_include_directories(pfme_equipment_foundation_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_equipment_foundation_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_equipment_foundation_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_equipment_foundation COMMAND pfme_equipment_foundation_tests)
    set_tests_properties(pfme_equipment_foundation PROPERTIES TIMEOUT 30)

    add_executable(pfme_playthrough_tests playthrough_tests.cpp)
    target_include_directories(pfme_playthrough_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_playthrough_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_playthrough_tests PRIVATE ARDUINO=100)
    # Seed 11 keeps the generated solo encounter within this level-one
    # playthrough fixture's available HP while still exercising real combat.
    add_test(NAME pfme_production_playthrough COMMAND pfme_playthrough_tests 2)
    set_tests_properties(pfme_production_playthrough PROPERTIES TIMEOUT 30)

    add_executable(pfme_menu_render_tests menu_render_tests.cpp)
    target_include_directories(pfme_menu_render_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_menu_render_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_menu_render_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_menu_rendering COMMAND pfme_menu_render_tests)
    set_tests_properties(pfme_menu_rendering PROPERTIES TIMEOUT 30)

    add_executable(pfme_town_scene_tests town_scene_tests.cpp)
    target_include_directories(pfme_town_scene_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_town_scene_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_town_scene_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_town_scene COMMAND pfme_town_scene_tests)
    set_tests_properties(pfme_town_scene PROPERTIES TIMEOUT 30)

    add_executable(pfme_puzzle_entry_tests puzzle_entry_tests.cpp)
    target_include_directories(pfme_puzzle_entry_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_puzzle_entry_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_puzzle_entry_tests PRIVATE ARDUINO=100)
    foreach(puzzle bell number brazier riddleman)
        add_test(NAME pfme_puzzle_entry_${puzzle}
            COMMAND pfme_puzzle_entry_tests ${puzzle})
        set_tests_properties(pfme_puzzle_entry_${puzzle} PROPERTIES TIMEOUT 30)
    endforeach()

    add_executable(pfme_action_economy_runtime_tests action_economy_tests.cpp)
    target_include_directories(pfme_action_economy_runtime_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_action_economy_runtime_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_action_economy_runtime_tests PRIVATE
        ARDUINO=100)
    add_test(NAME pfme_action_economy_runtime
        COMMAND pfme_action_economy_runtime_tests)
    set_tests_properties(pfme_action_economy_runtime PROPERTIES TIMEOUT 30)

    add_executable(pfme_combat_completion_tests combat_completion_tests.cpp)
    target_include_directories(pfme_combat_completion_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_combat_completion_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_combat_completion_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_combat_completion COMMAND pfme_combat_completion_tests)
    set_tests_properties(pfme_combat_completion PROPERTIES TIMEOUT 30)

    add_executable(pfme_save_slot_tests save_slot_tests.cpp)
    target_include_directories(pfme_save_slot_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_save_slot_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_save_slot_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_save_slots COMMAND pfme_save_slot_tests)
    set_tests_properties(pfme_save_slots PROPERTIES TIMEOUT 30)

    add_executable(pfme_spell_usability_tests spell_usability_tests.cpp)
    target_include_directories(pfme_spell_usability_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_spell_usability_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_spell_usability_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_spell_usability COMMAND pfme_spell_usability_tests)
    set_tests_properties(pfme_spell_usability PROPERTIES TIMEOUT 30)

    add_executable(pfme_item_interaction_tests item_interaction_tests.cpp)
    target_include_directories(pfme_item_interaction_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_item_interaction_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_item_interaction_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_item_interactions COMMAND pfme_item_interaction_tests)
    set_tests_properties(pfme_item_interactions PROPERTIES TIMEOUT 30)

    add_executable(pfme_party_item_authority_tests
        party_item_authority_tests.cpp)
    target_include_directories(pfme_party_item_authority_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_party_item_authority_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_party_item_authority_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_party_item_authority
        COMMAND pfme_party_item_authority_tests)
    set_tests_properties(pfme_party_item_authority PROPERTIES TIMEOUT 60)

    add_executable(pfme_monster_balance_tests monster_balance_tests.cpp)
    target_include_directories(pfme_monster_balance_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_monster_balance_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_monster_balance_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_monster_balance COMMAND pfme_monster_balance_tests)
    set_tests_properties(pfme_monster_balance PROPERTIES TIMEOUT 30)

    add_executable(pfme_action_pose_tests action_pose_tests.cpp)
    target_include_directories(pfme_action_pose_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_action_pose_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_action_pose_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_action_pose COMMAND pfme_action_pose_tests)
    set_tests_properties(pfme_action_pose PROPERTIES TIMEOUT 30)

    add_executable(pfme_torch_animation_tests torch_animation_tests.cpp)
    target_include_directories(pfme_torch_animation_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_torch_animation_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_torch_animation_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_torch_animation COMMAND pfme_torch_animation_tests)
    set_tests_properties(pfme_torch_animation PROPERTIES TIMEOUT 30)

    add_executable(pfme_bertram_room_tests bertram_room_tests.cpp)
    target_include_directories(pfme_bertram_room_tests PRIVATE
        host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_bertram_room_tests PRIVATE
        pfme_handheld_runtime)
    target_compile_definitions(pfme_bertram_room_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_bertram_room COMMAND pfme_bertram_room_tests)
    set_tests_properties(pfme_bertram_room PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
    add_executable(pfme_town_party_tests town_party_tests.cpp)
    target_include_directories(pfme_town_party_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_town_party_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_town_party_tests PRIVATE ARDUINO=100)
    foreach(size RANGE 1 4)
        add_test(NAME pfme_town_dungeon_${size} COMMAND pfme_town_party_tests ${size})
        add_test(NAME pfme_town_forest_${size} COMMAND pfme_town_party_tests ${size} forest)
    endforeach()
    foreach(size RANGE 1 4)
        if(size EQUAL 3)
            set(town_combat_seed 15)
        else()
            set(town_combat_seed 0)
        endif()
        add_test(NAME pfme_town_combat_${size} COMMAND pfme_town_party_tests ${size} combat ${town_combat_seed})
        set_tests_properties(pfme_town_combat_${size} PROPERTIES TIMEOUT 120)
    endforeach()
    add_test(NAME pfme_town_forest_combat_3 COMMAND pfme_town_party_tests 3 forest-combat)
    add_test(NAME pfme_town_forest_combat_4 COMMAND pfme_town_party_tests 4 forest-combat)
    add_test(NAME pfme_town_forest_initiative_3 COMMAND pfme_town_party_tests 3 forest-initiative)
    add_test(NAME pfme_town_forest_initiative_4 COMMAND pfme_town_party_tests 4 forest-initiative)
    add_test(NAME pfme_town_separate_parties COMMAND pfme_town_party_tests 2 separate)
    add_test(NAME pfme_town_party_cohesion COMMAND pfme_town_party_tests 4 cohesion)
    set_tests_properties(pfme_town_party_cohesion PROPERTIES TIMEOUT 120)
    add_executable(pfme_controller_tests controller_tests.cpp)
    target_include_directories(pfme_controller_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_controller_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_controller_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_controller_isolation COMMAND pfme_controller_tests)
endif()

if(BUILD_TESTING)
    add_executable(pfme_multicontroller_tests multicontroller_tests.cpp)
    target_include_directories(pfme_multicontroller_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_multicontroller_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_multicontroller_tests PRIVATE ARDUINO=100)
    foreach(party_size RANGE 1 4)
        add_test(NAME pfme_exploration_${party_size} COMMAND pfme_multicontroller_tests ${party_size})
    endforeach()
endif()

if(BUILD_TESTING)
    add_test(NAME pfme_party_mixed_classes COMMAND pfme_multicontroller_tests 4 mixed 2)
    add_test(NAME pfme_party_world_effects COMMAND pfme_multicontroller_tests 2 world-effects 2)
    add_test(NAME pfme_party_lifecycle COMMAND pfme_multicontroller_tests 4 lifecycle 2)
    add_test(NAME pfme_party_combat_1 COMMAND pfme_multicontroller_tests 1 combat 0)
    add_test(NAME pfme_party_combat_2 COMMAND pfme_multicontroller_tests 2 combat 0)
    add_test(NAME pfme_party_combat_3 COMMAND pfme_multicontroller_tests 3 combat 1)
    add_test(NAME pfme_party_combat_4 COMMAND pfme_multicontroller_tests 4 combat 2)
    add_test(NAME pfme_undead_party_2 COMMAND pfme_multicontroller_tests 2 undead 5)
    add_test(NAME pfme_undead_party_4 COMMAND pfme_multicontroller_tests 4 undead 4)
    set_tests_properties(pfme_exploration_1 pfme_exploration_2 pfme_exploration_3 pfme_exploration_4
        pfme_party_combat_1 pfme_party_combat_2 pfme_party_combat_3 pfme_party_combat_4
        PROPERTIES RUN_SERIAL TRUE TIMEOUT 120)
endif()

if(BUILD_TESTING)
    add_executable(pfme_audio_stream_tests audio_tests.cpp)
    target_include_directories(pfme_audio_stream_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_audio_stream_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_audio_stream_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_original_audio_stream COMMAND pfme_audio_stream_tests)
    set_tests_properties(pfme_original_audio_stream PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING)
    add_executable(pfme_text_input_tests text_input_tests.cpp)
    target_include_directories(pfme_text_input_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_text_input_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_text_input_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_text_input_isolation COMMAND pfme_text_input_tests)
endif()

if(BUILD_TESTING)
    add_executable(pfme_account_save_tests account_save_tests.cpp)
    target_include_directories(pfme_account_save_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_account_save_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_account_save_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_account_characters COMMAND pfme_account_save_tests)
    add_executable(pfme_admin_map_tests admin_map_tests.cpp)
    target_include_directories(pfme_admin_map_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_admin_map_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_admin_map_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_admin_map COMMAND pfme_admin_map_tests)
    add_executable(pfme_admin_combat_tests admin_combat_tests.cpp)
    target_include_directories(pfme_admin_combat_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_admin_combat_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_admin_combat_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_admin_combat COMMAND pfme_admin_combat_tests)
    add_executable(pfme_admin_monster_tests admin_monster_tests.cpp)
    target_include_directories(pfme_admin_monster_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
    target_link_libraries(pfme_admin_monster_tests PRIVATE pfme_handheld_runtime)
    target_compile_definitions(pfme_admin_monster_tests PRIVATE ARDUINO=100)
    add_test(NAME pfme_admin_monster COMMAND pfme_admin_monster_tests)
    set_tests_properties(pfme_account_characters PROPERTIES TIMEOUT 90)
endif()

if(BUILD_TESTING)
 add_executable(pfme_capacity_tests capacity_tests.cpp)
 target_include_directories(pfme_capacity_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_capacity_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_capacity_tests PRIVATE ARDUINO=100)
 foreach(accounts 1 4 8 12 16 20)
  add_test(NAME pfme_capacity_${accounts} COMMAND pfme_capacity_tests ${accounts})
  set_tests_properties(pfme_capacity_${accounts} PROPERTIES TIMEOUT 300)
 endforeach()
endif()

if(BUILD_TESTING)
 add_test(NAME pfme_capacity_forest_20 COMMAND pfme_capacity_tests 20 forest)
 set_tests_properties(pfme_capacity_forest_20 PROPERTIES TIMEOUT 300)
endif()

if(BUILD_TESTING)
 add_executable(pfme_puzzle_pass_tests puzzle_pass_tests.cpp)
 target_include_directories(pfme_puzzle_pass_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_puzzle_pass_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_puzzle_pass_tests PRIVATE ARDUINO=100)
 foreach(mode bell bypass generation number-generation production multiplayer)
  add_test(NAME pfme_puzzle_pass_${mode} COMMAND pfme_puzzle_pass_tests ${mode})
  set_tests_properties(pfme_puzzle_pass_${mode} PROPERTIES TIMEOUT 180)
 endforeach()
endif()

if(BUILD_TESTING)
 add_executable(pfme_rest_recovery_tests rest_recovery_tests.cpp)
 target_include_directories(pfme_rest_recovery_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_rest_recovery_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_rest_recovery_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_rest_level1 COMMAND pfme_rest_recovery_tests 1)
 add_test(NAME pfme_rest_cleric_level2 COMMAND pfme_rest_recovery_tests 2)
 add_test(NAME pfme_rest_wizard_level2 COMMAND pfme_rest_recovery_tests 2 wizard)
endif()

if(BUILD_TESTING)
 add_executable(pfme_playtest_movement_tests playtest_movement_tests.cpp)
 target_include_directories(pfme_playtest_movement_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_playtest_movement_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_playtest_movement_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_playtest_movement_dungeon COMMAND pfme_playtest_movement_tests)
 add_test(NAME pfme_playtest_movement_forest COMMAND pfme_playtest_movement_tests forest)
endif()

if(BUILD_TESTING)
 add_executable(pfme_test_character_tests test_character_tests.cpp)
 target_include_directories(pfme_test_character_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_test_character_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_test_character_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_test_characters COMMAND pfme_test_character_tests)
 set_tests_properties(pfme_test_characters PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_town_equipment_tests town_equipment_tests.cpp)
 target_include_directories(pfme_town_equipment_tests PRIVATE host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_town_equipment_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_town_equipment_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_town_equipment COMMAND pfme_town_equipment_tests)
 set_tests_properties(pfme_town_equipment PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING)
 add_executable(pfme_merchant_demand_tests merchant_demand_tests.cpp)
 target_include_directories(pfme_merchant_demand_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_merchant_demand_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_merchant_demand_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_merchant_demand COMMAND pfme_merchant_demand_tests)
 set_tests_properties(pfme_merchant_demand PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING)
 add_executable(pfme_mundane_loot_tests mundane_loot_tests.cpp)
 target_include_directories(pfme_mundane_loot_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_mundane_loot_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_mundane_loot_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_mundane_loot COMMAND pfme_mundane_loot_tests)
 set_tests_properties(pfme_mundane_loot PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING)
 add_executable(pfme_search_tests search_tests.cpp)
 target_include_directories(pfme_search_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_search_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_search_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_search COMMAND pfme_search_tests)
 set_tests_properties(pfme_search PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING)
 add_executable(pfme_pit_trap_tests pit_trap_tests.cpp)
 target_include_directories(pfme_pit_trap_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_pit_trap_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_pit_trap_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_collapsing_pits COMMAND pfme_pit_trap_tests)
 set_tests_properties(pfme_collapsing_pits PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_antidote_tests antidote_tests.cpp)
 target_include_directories(pfme_antidote_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_antidote_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_antidote_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_antidote_consumable COMMAND pfme_antidote_tests)
 set_tests_properties(pfme_antidote_consumable PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_potion_tests potion_tests.cpp)
 target_include_directories(pfme_potion_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_potion_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_potion_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_potions COMMAND pfme_potion_tests)
 set_tests_properties(pfme_potions PROPERTIES TIMEOUT 90)
 add_executable(pfme_potion_multiplayer_tests potion_tests.cpp)
 target_include_directories(pfme_potion_multiplayer_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_potion_multiplayer_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_potion_multiplayer_tests PRIVATE
     ARDUINO=100 PFME_POTION_MULTIPLAYER_TEST)
 add_test(NAME pfme_potion_multiplayer COMMAND pfme_potion_multiplayer_tests)
 set_tests_properties(pfme_potion_multiplayer PROPERTIES TIMEOUT 90)
endif()

if(BUILD_TESTING)
 add_executable(pfme_spider_redesign_tests spider_redesign_tests.cpp)
 target_include_directories(pfme_spider_redesign_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_spider_redesign_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_spider_redesign_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_spider_redesign COMMAND pfme_spider_redesign_tests)
 set_tests_properties(pfme_spider_redesign PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_classic_phase_spider_tests classic_phase_spider_tests.cpp)
 target_include_directories(pfme_classic_phase_spider_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_classic_phase_spider_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_classic_phase_spider_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_classic_phase_spider COMMAND pfme_classic_phase_spider_tests)
 set_tests_properties(pfme_classic_phase_spider PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_classic_bulette_tests classic_bulette_tests.cpp)
 target_include_directories(pfme_classic_bulette_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_classic_bulette_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_classic_bulette_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_classic_bulette COMMAND pfme_classic_bulette_tests)
 set_tests_properties(pfme_classic_bulette PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_classic_drider_manticore_tests
     classic_drider_manticore_tests.cpp)
 target_include_directories(pfme_classic_drider_manticore_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_classic_drider_manticore_tests PRIVATE
     pfme_handheld_runtime)
 target_compile_definitions(pfme_classic_drider_manticore_tests PRIVATE
     ARDUINO=100)
 add_test(NAME pfme_classic_drider_manticore
     COMMAND pfme_classic_drider_manticore_tests)
 set_tests_properties(pfme_classic_drider_manticore PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_classic_breath_tests classic_breath_tests.cpp)
 target_include_directories(pfme_classic_breath_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_classic_breath_tests PRIVATE
     pfme_handheld_runtime)
 target_compile_definitions(pfme_classic_breath_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_classic_breath COMMAND pfme_classic_breath_tests)
 set_tests_properties(pfme_classic_breath PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_classic_hydra_tests classic_hydra_tests.cpp)
 target_include_directories(pfme_classic_hydra_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_classic_hydra_tests PRIVATE
     pfme_handheld_runtime)
 target_compile_definitions(pfme_classic_hydra_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_classic_hydra COMMAND pfme_classic_hydra_tests)
 set_tests_properties(pfme_classic_hydra PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_tarrasque_tests tarrasque_tests.cpp)
 target_include_directories(pfme_tarrasque_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_tarrasque_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_tarrasque_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_tarrasque COMMAND pfme_tarrasque_tests)
 set_tests_properties(pfme_tarrasque PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_classic_variant_tests classic_variant_tests.cpp)
 target_include_directories(pfme_classic_variant_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_classic_variant_tests PRIVATE
     pfme_handheld_runtime)
 target_compile_definitions(pfme_classic_variant_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_classic_variants COMMAND pfme_classic_variant_tests)
 set_tests_properties(pfme_classic_variants PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING)
 add_executable(pfme_classic_balance_audit classic_balance_audit.cpp)
 target_include_directories(pfme_classic_balance_audit PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_classic_balance_audit PRIVATE
     pfme_handheld_runtime)
 target_compile_definitions(pfme_classic_balance_audit PRIVATE ARDUINO=100)
endif()

if(BUILD_TESTING)
 add_executable(pfme_undead_balance_audit undead_balance_audit.cpp)
 target_include_directories(pfme_undead_balance_audit PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_undead_balance_audit PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_undead_balance_audit PRIVATE ARDUINO=100)
endif()

if(BUILD_TESTING)
 add_executable(pfme_undead_combat_audit undead_combat_audit.cpp)
 target_include_directories(pfme_undead_combat_audit PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_undead_combat_audit PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_undead_combat_audit PRIVATE ARDUINO=100)
 add_test(NAME pfme_undead_combat_audit COMMAND pfme_undead_combat_audit)
endif()

if(BUILD_TESTING)
 add_executable(pfme_undead_condition_audit undead_condition_audit.cpp)
 target_include_directories(pfme_undead_condition_audit PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_undead_condition_audit PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_undead_condition_audit PRIVATE ARDUINO=100)
 add_test(NAME pfme_undead_condition_audit COMMAND pfme_undead_condition_audit)
endif()

if(BUILD_TESTING)
 add_executable(pfme_undead_defense_tests undead_defense_tests.cpp)
 target_include_directories(pfme_undead_defense_tests PRIVATE
     host ../browser/host ../browser/third_party/adafruit_gfx)
 target_link_libraries(pfme_undead_defense_tests PRIVATE pfme_handheld_runtime)
 target_compile_definitions(pfme_undead_defense_tests PRIVATE ARDUINO=100)
 add_test(NAME pfme_undead_defenses COMMAND pfme_undead_defense_tests)
endif()

if(BUILD_TESTING)
 add_test(NAME pfme_undead_legendary_party_2
     COMMAND pfme_multicontroller_tests 2 undead-legendary 5)
 add_test(NAME pfme_undead_legendary_party_4
     COMMAND pfme_multicontroller_tests 4 undead-legendary 15)
 set_tests_properties(pfme_undead_legendary_party_2
     pfme_undead_legendary_party_4 PROPERTIES RUN_SERIAL TRUE TIMEOUT 120)
endif()

if(BUILD_TESTING)
 add_test(NAME pfme_undead_combat_party_1
     COMMAND pfme_multicontroller_tests 1 undead-combat 10)
 add_test(NAME pfme_undead_combat_party_2
     COMMAND pfme_multicontroller_tests 2 undead-combat 5)
 add_test(NAME pfme_undead_combat_party_4
     COMMAND pfme_multicontroller_tests 4 undead-combat 15)
 set_tests_properties(pfme_undead_combat_party_1
     pfme_undead_combat_party_2 pfme_undead_combat_party_4
     PROPERTIES RUN_SERIAL TRUE TIMEOUT 120)
endif()
