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
