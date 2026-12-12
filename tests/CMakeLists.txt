add_executable(cs2overlay_grenade_lifecycle_tests grenade_lifecycle_tests.cpp)
target_include_directories(cs2overlay_grenade_lifecycle_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
if(MSVC)
  target_compile_options(cs2overlay_grenade_lifecycle_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.grenade_lifecycle COMMAND cs2overlay_grenade_lifecycle_tests)

add_executable(cs2overlay_local_geometry_tests
  local_geometry_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/core/sdk/offset_parser.cpp
  ${CMAKE_SOURCE_DIR}/src/core/math/math.cpp
)
target_include_directories(cs2overlay_local_geometry_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_local_geometry_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_local_geometry_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_local_geometry_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.local_geometry COMMAND cs2overlay_local_geometry_tests)

add_executable(cs2overlay_bullet_effects_tests
  bullet_effects_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/esp/bullet_effects.cpp
  ${CMAKE_SOURCE_DIR}/src/features/esp/bullet_tracers.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/collision_map.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/collision_world.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/map_geometry.cpp
  ${CMAKE_SOURCE_DIR}/src/render/draw/draw_list.cpp
)
target_include_directories(cs2overlay_bullet_effects_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_bullet_effects_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_bullet_effects_tests PRIVATE genesis_imgui nlohmann_json::nlohmann_json ole32 windowscodecs)
if(MSVC)
  target_compile_options(cs2overlay_bullet_effects_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.bullet_effects COMMAND cs2overlay_bullet_effects_tests ${CMAKE_BINARY_DIR}/bullet-effects-preview/gallery.png)
set_tests_properties(cs2overlay.bullet_effects PROPERTIES TIMEOUT 20)

add_executable(cs2overlay_grenade_tests
  grenade_physics_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/map_geometry.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/collision_world.cpp
  ${CMAKE_SOURCE_DIR}/src/features/grenades/prediction.cpp
)
target_include_directories(cs2overlay_grenade_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_grenade_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_grenade_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_grenade_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.grenade_physics COMMAND cs2overlay_grenade_tests)

add_executable(cs2overlay_grenade_reader_tests
  grenade_reader_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/core/game/grenade_reader.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/active_weapon.cpp
)
target_include_directories(cs2overlay_grenade_reader_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
if(MSVC)
  target_compile_options(cs2overlay_grenade_reader_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.grenade_reader COMMAND cs2overlay_grenade_reader_tests)

add_executable(cs2overlay_offset_tests
  offset_parser_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/core/sdk/offset_parser.cpp
  ${CMAKE_SOURCE_DIR}/src/core/sdk/offsets.cpp
)
target_include_directories(cs2overlay_offset_tests PRIVATE
  ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(cs2overlay_offset_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_offset_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.offset_parser COMMAND cs2overlay_offset_tests)

add_executable(cs2overlay_chams_pose_tests
  chams_pose_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/chams/chams_pose.cpp
)
target_include_directories(cs2overlay_chams_pose_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
if(MSVC)
  target_compile_options(cs2overlay_chams_pose_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.chams_pose COMMAND cs2overlay_chams_pose_tests)

add_executable(cs2overlay_game_state_tests
  game_state_store_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/core/game/game_state_store.cpp
)
target_include_directories(cs2overlay_game_state_tests PRIVATE
  ${CMAKE_SOURCE_DIR}/src
)
if(MSVC)
  target_compile_options(cs2overlay_game_state_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.game_state_store COMMAND cs2overlay_game_state_tests)

add_executable(cs2overlay_frame_presentation_tests frame_presentation_tests.cpp)
target_include_directories(cs2overlay_frame_presentation_tests PRIVATE
  ${CMAKE_SOURCE_DIR}/src
)
if(MSVC)
  target_compile_options(cs2overlay_frame_presentation_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.frame_presentation COMMAND cs2overlay_frame_presentation_tests)

add_executable(genesis_launcher_session_tests
  launcher_session_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/launcher/session.cpp
)
target_include_directories(genesis_launcher_session_tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(genesis_launcher_session_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(genesis_launcher_session_tests PRIVATE ole32)
if(MSVC)
  target_compile_options(genesis_launcher_session_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.launcher_session COMMAND genesis_launcher_session_tests)

add_executable(genesis_appearance_tests appearance_tests.cpp)
target_include_directories(genesis_appearance_tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(genesis_appearance_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(genesis_appearance_tests PRIVATE genesis_glass)
if(MSVC)
  target_compile_options(genesis_appearance_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.appearance COMMAND genesis_appearance_tests)

add_executable(cs2overlay_skin_patch_tests
  skin_patch_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/skin_patch.cpp
  ${CMAKE_SOURCE_DIR}/src/core/sdk/offset_parser.cpp
)
target_include_directories(cs2overlay_skin_patch_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_skin_patch_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_skin_patch_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_skin_patch_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.skin_patch COMMAND cs2overlay_skin_patch_tests)

add_executable(cs2overlay_active_weapon_tests
  active_weapon_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/active_weapon.cpp
)
target_include_directories(cs2overlay_active_weapon_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
if(MSVC)
  target_compile_options(cs2overlay_active_weapon_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.active_weapon COMMAND cs2overlay_active_weapon_tests)

add_executable(cs2overlay_weapon_inventory_tests
  weapon_inventory_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/weapon_inventory.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/skin_patch.cpp
)
target_include_directories(cs2overlay_weapon_inventory_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
if(MSVC)
  target_compile_options(cs2overlay_weapon_inventory_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.weapon_inventory COMMAND cs2overlay_weapon_inventory_tests)

add_executable(cs2overlay_skin_call_tests
  skin_call_program_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/weapon_visual_state.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/skin_call_program.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/glove_state.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/skin_image.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/skin_patch.cpp
)
target_include_directories(cs2overlay_skin_call_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_skin_call_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
  target_compile_options(cs2overlay_skin_call_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.skin_call COMMAND cs2overlay_skin_call_tests)
set_tests_properties(cs2overlay.skin_call PROPERTIES TIMEOUT 15)

add_executable(cs2overlay_glove_state_tests glove_state_tests.cpp ${CMAKE_SOURCE_DIR}/src/features/skins/glove_state.cpp)
target_include_directories(cs2overlay_glove_state_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_glove_state_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
  target_compile_options(cs2overlay_glove_state_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.glove_state COMMAND cs2overlay_glove_state_tests)

add_executable(cs2overlay_glove_diagnostics_tests
  glove_diagnostics_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/glove_diagnostics.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/glove_state.cpp
  ${CMAKE_SOURCE_DIR}/src/utils/logger.cpp)
target_include_directories(cs2overlay_glove_diagnostics_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_glove_diagnostics_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_glove_diagnostics_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_glove_diagnostics_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.glove_diagnostics COMMAND cs2overlay_glove_diagnostics_tests ${CMAKE_BINARY_DIR}/glove-debug-tests)
set_tests_properties(cs2overlay.glove_diagnostics PROPERTIES TIMEOUT 20)

add_executable(cs2overlay_skins_config_tests
  skins_config_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/config/config_manager.cpp
)
target_include_directories(cs2overlay_skins_config_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_skins_config_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_skins_config_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_skins_config_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.skins_config COMMAND cs2overlay_skins_config_tests)

add_executable(cs2overlay_config_validation_tests
  config_validation_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/config/config_manager.cpp
)
target_include_directories(cs2overlay_config_validation_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_config_validation_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_config_validation_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_config_validation_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.config_validation COMMAND cs2overlay_config_validation_tests)

add_executable(cs2overlay_input_manager_tests input_manager_tests.cpp)
add_executable(cs2overlay_input_feature_tests
  input_feature_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/aimbot/aimbot.cpp
  ${CMAKE_SOURCE_DIR}/src/features/triggerbot/triggerbot.cpp
  ${CMAKE_SOURCE_DIR}/src/features/rcs/rcs.cpp
  ${CMAKE_SOURCE_DIR}/src/core/math/math.cpp
)
foreach(input_test IN ITEMS cs2overlay_input_manager_tests cs2overlay_input_feature_tests)
  target_include_directories(${input_test} PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/external/imgui)
  target_compile_definitions(${input_test} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(${input_test} PRIVATE user32)
  if(MSVC)
    target_compile_options(${input_test} PRIVATE /W4 /utf-8 /permissive-)
  endif()
endforeach()
add_test(NAME cs2overlay.input_manager COMMAND cs2overlay_input_manager_tests)
add_test(NAME cs2overlay.input_features COMMAND cs2overlay_input_feature_tests)
set_tests_properties(cs2overlay.input_manager cs2overlay.input_features PROPERTIES TIMEOUT 15)

add_executable(cs2overlay_hud_behavior_tests
  hud_behavior_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/grenades/grenades.cpp
  ${CMAKE_SOURCE_DIR}/src/features/grenades/prediction.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/map_geometry.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/collision_world.cpp
  ${CMAKE_SOURCE_DIR}/src/utils/logger.cpp
  ${CMAKE_SOURCE_DIR}/src/features/bomb/bomb.cpp
  ${CMAKE_SOURCE_DIR}/src/features/misc/misc.cpp
  ${CMAKE_SOURCE_DIR}/src/features/radar/radar.cpp
  ${CMAKE_SOURCE_DIR}/src/features/sound_esp/sound_esp.cpp
  ${CMAKE_SOURCE_DIR}/src/render/draw/draw_list.cpp
  ${CMAKE_SOURCE_DIR}/src/core/math/math.cpp
)
target_include_directories(cs2overlay_hud_behavior_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_hud_behavior_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_hud_behavior_tests PRIVATE genesis_imgui nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_hud_behavior_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.hud_behavior COMMAND cs2overlay_hud_behavior_tests)
set_tests_properties(cs2overlay.hud_behavior PROPERTIES TIMEOUT 15)

add_executable(cs2overlay_knife_model_tests
  knife_model_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/knife_inventory.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/knife_model_program.cpp
)
target_include_directories(cs2overlay_knife_model_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_knife_model_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
  target_compile_options(cs2overlay_knife_model_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.knife_model COMMAND cs2overlay_knife_model_tests)

add_executable(cs2overlay_cosmetic_catalog_tests
  cosmetic_catalog_tests.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/cosmetic_catalog.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/agent_model_program.cpp
)
target_include_directories(cs2overlay_cosmetic_catalog_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_cosmetic_catalog_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_cosmetic_catalog_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_cosmetic_catalog_tests PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.cosmetic_catalog COMMAND cs2overlay_cosmetic_catalog_tests ${CMAKE_SOURCE_DIR}/assets/cosmetics/catalog.json)
set_tests_properties(cs2overlay.cosmetic_catalog PROPERTIES TIMEOUT 15)

add_executable(cs2overlay_skin_browser_preview
  skin_browser_preview.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/tab_skins.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/cosmetic_images.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/ui_components.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/menu_theme.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/cosmetic_catalog.cpp
  ${CMAKE_SOURCE_DIR}/src/config/config_manager.cpp
)
target_include_directories(cs2overlay_skin_browser_preview PRIVATE ${CMAKE_SOURCE_DIR}/src)
genesis_stage_fonts(cs2overlay_skin_browser_preview)
target_compile_definitions(cs2overlay_skin_browser_preview PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_skin_browser_preview PRIVATE genesis_glass nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_skin_browser_preview PRIVATE /W4 /utf-8 /permissive-)
endif()
add_custom_command(TARGET cs2overlay_skin_browser_preview POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/cosmetics" "$<TARGET_FILE_DIR:cs2overlay_skin_browser_preview>/assets/cosmetics")
add_test(NAME cs2overlay.skin_browser COMMAND cs2overlay_skin_browser_preview ${CMAKE_BINARY_DIR}/skin-browser-preview)
set_tests_properties(cs2overlay.skin_browser PROPERTIES TIMEOUT 30)

find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)

add_executable(cs2overlay_menu_preview
  menu_preview.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/menu.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/menu_theme.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/ui_components.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/tab_visuals.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/visual_aids.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/tab_legit.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/tab_settings.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/tab_skins.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/player_preview.cpp
  ${CMAKE_SOURCE_DIR}/src/render/menu/cosmetic_images.cpp
  ${CMAKE_SOURCE_DIR}/src/render/model_preview.cpp
  ${CMAKE_SOURCE_DIR}/src/features/skins/cosmetic_catalog.cpp
  ${CMAKE_SOURCE_DIR}/src/features/esp/bullet_effects.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/collision_world.cpp
  ${CMAKE_SOURCE_DIR}/src/core/world/map_geometry.cpp
  ${CMAKE_SOURCE_DIR}/src/render/draw/draw_list.cpp
  ${CMAKE_SOURCE_DIR}/src/config/config_manager.cpp
)
target_include_directories(cs2overlay_menu_preview PRIVATE ${CMAKE_SOURCE_DIR}/src)
genesis_stage_fonts(cs2overlay_menu_preview)
target_compile_definitions(cs2overlay_menu_preview PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_menu_preview PRIVATE genesis_glass nlohmann_json::nlohmann_json windowscodecs)
if(MSVC)
  target_compile_options(cs2overlay_menu_preview PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.menu_layout COMMAND cs2overlay_menu_preview ${CMAKE_BINARY_DIR}/menu-preview)
set_tests_properties(cs2overlay.menu_layout PROPERTIES TIMEOUT 60)

add_executable(cs2overlay_map_geometry_compare map_geometry_compare.cpp ${CMAKE_SOURCE_DIR}/src/core/world/map_geometry.cpp)
target_include_directories(cs2overlay_map_geometry_compare PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(cs2overlay_map_geometry_compare PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cs2overlay_map_geometry_compare PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(cs2overlay_map_geometry_compare PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME cs2overlay.map_packer COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/map_packer_tests.py $<TARGET_FILE:cs2overlay_map_geometry_compare>)
set_tests_properties(cs2overlay.map_packer PROPERTIES TIMEOUT 30)
