cmake_minimum_required(VERSION 3.24)
project(cs2overlay VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CS2OVERLAY_MUTATE_BINARY "Randomize the built executable (breaks reproducible builds)" OFF)
option(CS2OVERLAY_BUILD_TESTS "Build project unit tests" ON)
option(CS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY "Read cosmetic state and log it without dispatching cosmetic changes" OFF)

# ── Dependencies ──────────────────────────────────────────────────────────────

# nlohmann::json via FetchContent
include(FetchContent)

# CMP0135: Use actual file timestamp for extracted content (avoid warning)
cmake_policy(SET CMP0135 NEW)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# ── ImGui sources ─────────────────────────────────────────────────────────────

set(IMGUI_DIR "external/imgui")
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/${IMGUI_DIR}/imgui.cpp")
  message(FATAL_ERROR
    "Dear ImGui is missing. Run: git submodule update --init --recursive")
endif()
# NOTE: If you add or remove ImGui files, re-run CMake configuration.
set(IMGUI_SOURCES
    "${IMGUI_DIR}/imgui.cpp"
    "${IMGUI_DIR}/imgui_demo.cpp"
    "${IMGUI_DIR}/imgui_draw.cpp"
    "${IMGUI_DIR}/imgui_tables.cpp"
    "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_win32.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_dx11.cpp"
)

# NOTE: New source files must be added to this list explicitly. The previous
# GLOB_RECURSE hid new files from incremental builds until re-configuration.
set(SOURCES
    src/main.cpp
    src/config/config_manager.cpp
    src/core/application/application.cpp
    src/core/game/game_manager.cpp
    src/core/game/game_manager_getters.cpp
    src/core/game/game_state_store.cpp
    src/core/game/visibility_manager.cpp
    src/core/game/grenade_reader.cpp
    src/core/world/map_geometry.cpp
    src/core/world/collision_world.cpp
    src/core/world/collision_map.cpp
    src/features/esp/bullet_effects.cpp
    src/features/esp/bullet_tracers.cpp
    src/features/grenades/prediction.cpp
    src/features/grenades/grenades.cpp
    src/core/math/math.cpp
    src/core/memory/pattern_scanner.cpp
    src/core/process/module.cpp
    src/core/process/process.cpp
    src/core/process/stealth.cpp
    src/core/sdk/offsets.cpp
    src/core/sdk/offset_applier.cpp
    src/core/sdk/offset_file_loader.cpp
    src/core/sdk/offset_loader.cpp
    src/core/sdk/offset_parser.cpp
    src/core/sdk/updater.cpp
    src/features/feature_manager.cpp
    src/features/skins/skins.cpp
    src/features/skins/cosmetic_catalog.cpp
    src/features/skins/agent_model_program.cpp
    src/features/skins/skin_patch.cpp
    src/features/skins/skin_call_program.cpp
    src/features/skins/glove_state.cpp
    src/features/skins/glove_diagnostics.cpp
    src/features/skins/skin_image.cpp
    src/features/skins/active_weapon.cpp
    src/features/skins/weapon_inventory.cpp
    src/features/skins/weapon_visual_state.cpp
    src/features/skins/knife_inventory.cpp
    src/features/skins/knife_model.cpp
    src/features/skins/knife_model_program.cpp
    src/features/aimbot/aimbot.cpp
    src/features/bomb/bomb.cpp
    src/features/chams/chams.cpp
    src/features/chams/chams_pose.cpp
    src/features/debug_overlay/debug_overlay.cpp
    src/features/esp/esp.cpp
    src/features/misc/misc.cpp
    src/features/radar/radar.cpp
    src/features/rcs/rcs.cpp
    src/features/sound_esp/sound_esp.cpp
    src/features/triggerbot/triggerbot.cpp
    src/input/input_manager.cpp
    src/render/draw/draw_list.cpp
    src/render/menu/menu.cpp
    src/render/menu/menu_theme.cpp
    src/render/menu/player_preview.cpp
    src/render/menu/tab_legit.cpp
    src/render/menu/tab_settings.cpp
    src/render/menu/tab_skins.cpp
    src/render/menu/cosmetic_images.cpp
    src/render/menu/tab_visuals.cpp
    src/render/menu/visual_aids.cpp
    src/render/menu/ui_components.cpp
    src/render/model_preview.cpp
    src/render/overlay/overlay.cpp
    src/render/renderer/imgui_manager.cpp
    src/render/renderer/renderer.cpp
    src/utils/logger.cpp
)

add_library(genesis_imgui STATIC ${IMGUI_SOURCES})
set_target_properties(genesis_imgui PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)
target_compile_definitions(genesis_imgui PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_include_directories(genesis_imgui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/${IMGUI_DIR}")
target_link_libraries(genesis_imgui PUBLIC d3d11 d3dcompiler dwmapi gdi32)

add_executable(cs2overlay ${SOURCES})
add_library(genesis_glass STATIC src/ui/glass.cpp src/ui/appearance.cpp)
set_target_properties(genesis_glass PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
target_compile_definitions(genesis_glass PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(genesis_glass PUBLIC genesis_imgui PRIVATE ole32 shell32 user32 windowscodecs)

add_executable(GenesisLauncher WIN32
    src/launcher/main.cpp
    src/launcher/session.cpp
)
target_compile_definitions(GenesisLauncher PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_include_directories(GenesisLauncher PRIVATE src)
target_link_libraries(GenesisLauncher PRIVATE genesis_glass user32 ole32 dxgi)
# Keep build products apart from the Release directory installed by build.bat.
set_target_properties(cs2overlay GenesisLauncher PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

target_compile_definitions(cs2overlay PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    CS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY=$<BOOL:${CS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY}>
)

if(MSVC)
  target_compile_options(cs2overlay PRIVATE /W4 /utf-8 /permissive-)
  target_compile_options(GenesisLauncher PRIVATE /W4 /utf-8 /permissive-)
  target_compile_options(genesis_glass PRIVATE /W4 /utf-8 /permissive-)
endif()

target_include_directories(cs2overlay PRIVATE
    src
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)

# Add minimal linking for windows
target_link_libraries(cs2overlay PRIVATE genesis_glass user32 dxgi dcomp winmm wininet ntdll psapi dxguid ole32 windowscodecs nlohmann_json::nlohmann_json)

# ── Post-build: mutate EXE signature so each build has a unique SHA256 ──
set(MUTATE_SCRIPT "${CMAKE_SOURCE_DIR}/scripts/mutate_signature.ps1")
if(CS2OVERLAY_MUTATE_BINARY AND EXISTS "${MUTATE_SCRIPT}")
  add_custom_command(
    TARGET cs2overlay POST_BUILD
    COMMAND powershell -ExecutionPolicy Bypass -NonInteractive
            -File "${MUTATE_SCRIPT}"
            -ExePath "$<TARGET_FILE:cs2overlay>"
    COMMENT "Mutating EXE signature..."
    VERBATIM
  )
endif()

install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/player_preview"
    DESTINATION assets COMPONENT PlayerPreviewAssets OPTIONAL
    FILES_MATCHING PATTERN "*.glb" PATTERN "catalog.json"
)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/maps"
    DESTINATION assets COMPONENT MapAssets OPTIONAL
    FILES_MATCHING PATTERN "*.glb"
)
install(FILES "${CMAKE_SOURCE_DIR}/assets/map_geometry_manifest.json"
    DESTINATION assets OPTIONAL)
install(FILES assets/skin_preview/ak47.glb assets/skin_preview/m4a1s.glb assets/skin_preview/glock.glb
    DESTINATION assets/skin_preview COMPONENT SkinPreviewAssets OPTIONAL)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/cosmetics" DESTINATION assets)
install(TARGETS cs2overlay GenesisLauncher RUNTIME DESTINATION .)
add_custom_command(TARGET GenesisLauncher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:GenesisLauncher>/assets/launcher"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/launcher/bluebackground.jpg"
        "$<TARGET_FILE_DIR:GenesisLauncher>/assets/launcher/bluebackground.jpg"
    VERBATIM
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/assets/launcher/bluebackground.jpg"
    DESTINATION assets/launcher)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/" DESTINATION fonts)

function(genesis_stage_fonts target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/fonts"
        "$<TARGET_FILE_DIR:${target}>/fonts"
    VERBATIM)
endfunction()
genesis_stage_fonts(cs2overlay)
genesis_stage_fonts(GenesisLauncher)

include(CTest)
if(BUILD_TESTING AND CS2OVERLAY_BUILD_TESTS AND EXISTS "${CMAKE_SOURCE_DIR}/tests/CMakeLists.txt")
  add_subdirectory(tests)
endif()
