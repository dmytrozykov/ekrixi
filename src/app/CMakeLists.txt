find_package(Jolt CONFIG REQUIRED)

# The world (blocks, chunks, generation, streaming) and the game rules
# (inventory, block breaking, drops): CPU data only, a library so the tests can
# link it.
add_library(ekrixi_game STATIC
    src/gameplay/break_progress.cpp
    src/gameplay/camera_bob.cpp
    src/gameplay/crafting.cpp
    src/gameplay/drop_world.cpp
    src/gameplay/health.cpp
    src/gameplay/inventory.cpp
    src/gameplay/tree_fall.cpp
    src/world/basic_generator.cpp
    src/world/block_registry.cpp
    src/world/chunk.cpp
    src/world/flat_generator.cpp
    src/world/noise.cpp
    src/world/raycast.cpp
    src/world/tree_crown.cpp
    src/world/world.cpp
    src/world/world_generator.cpp
)

target_include_directories(ekrixi_game PUBLIC include)
target_link_libraries(ekrixi_game
    PUBLIC ekrixi_core bgfx::bx
    PRIVATE nlohmann_json::nlohmann_json Jolt::Jolt
)

if(MSVC)
    target_compile_options(ekrixi_game PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi_game PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()

# How the world is drawn: meshing, and the GPU resources made from the meshes.
add_library(ekrixi_world_renderer STATIC
    src/world_renderer/block_renderer.cpp
    src/world_renderer/chunk_mesh_queue.cpp
    src/world_renderer/chunk_mesher.cpp
    src/world_renderer/chunk_renderer.cpp
    src/world_renderer/crown_packing.cpp
    src/world_renderer/particle_renderer.cpp
    src/world_renderer/vegetation_renderer.cpp
    src/world_renderer/world_render_resources.cpp
    src/world_renderer/world_render_system.cpp
)

target_include_directories(ekrixi_world_renderer PUBLIC include)
target_link_libraries(ekrixi_world_renderer PUBLIC ekrixi_game ekrixi_render)

if(MSVC)
    target_compile_options(ekrixi_world_renderer PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi_world_renderer PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()

# The game itself: debug UI and the Game application, plus the per-platform
# entry point.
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
    src/ui/hud.cpp
    src/ui/menu.cpp
    src/ui/rml_input.cpp
    src/ui/rml_system.cpp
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
    ekrixi_world_renderer
    ekrixi_game
    ekrixi_core
    ekrixi_render
    nlohmann_json::nlohmann_json
    RmlUi::RmlUi
)

if(MSVC)
    target_compile_options(ekrixi PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
