# The game itself: the Game application, player, settings and debug UI, plus
# the per-platform entry point. game/ui adds the menus and HUD.
set(EKRIXI_ENTRY_SOURCE src/main_posix.cpp)
set(EKRIXI_EXE_FLAGS "")
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(EKRIXI_ENTRY_SOURCE src/main_win32.cpp)
    # Dev builds keep a console for logs; the ship build is a pure GUI program.
    if(NOT EKRIXI_DEBUG_OVERLAY)
        set(EKRIXI_EXE_FLAGS WIN32)
    endif()
endif()

add_executable(ekrixi ${EKRIXI_EXE_FLAGS}
    ${EKRIXI_ENTRY_SOURCE}
    src/game.cpp
    src/game_session.cpp
    src/interaction_system.cpp
    src/player/player.cpp
    src/player/player_controller.cpp
    src/settings.cpp
    src/world_effects.cpp
)

if(EKRIXI_DEBUG_OVERLAY)
    target_sources(ekrixi PRIVATE src/debug/debug_overlay.cpp)
endif()

ekrixi_compile_textures(ekrixi ASSET_DIR ${CMAKE_SOURCE_DIR}/assets)
ekrixi_copy_data(ekrixi ASSET_DIR ${CMAKE_SOURCE_DIR}/assets)

target_include_directories(ekrixi PRIVATE include)

target_compile_definitions(ekrixi PRIVATE
    EKRIXI_VERSION="${PROJECT_VERSION}"
    EKRIXI_DEBUG_OVERLAY=$<BOOL:${EKRIXI_DEBUG_OVERLAY}>
)

target_link_libraries(ekrixi PRIVATE
    game_world_render
    gameplay
    game_world
    game_content
    engine_render
    engine_jobs
    engine_core
    nlohmann_json::nlohmann_json
    RmlUi::RmlUi
)

if(MSVC)
    target_compile_options(ekrixi PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
