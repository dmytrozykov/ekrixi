# The world (blocks, chunks, meshing, generation, streaming) is a library so
# the tests can link it.
# BS::thread_pool is a single header; its vcpkg port has no CMake config.
find_path(BS_THREAD_POOL_INCLUDE_DIR "BS_thread_pool.hpp" REQUIRED)
find_package(Threads REQUIRED)

add_library(ekrixi_world STATIC
    src/world/basic_generator.cpp
    src/world/block_registry.cpp
    src/world/chunk.cpp
    src/world/chunk_mesher.cpp
    src/world/chunk_renderer.cpp
    src/world/flat_generator.cpp
    src/world/noise.cpp
    src/world/tree_crown.cpp
    src/world/raycast.cpp
    src/world/world.cpp
    src/world/world_generator.cpp
)

target_include_directories(ekrixi_world PUBLIC include)
target_include_directories(ekrixi_world PRIVATE ${BS_THREAD_POOL_INCLUDE_DIR})
target_link_libraries(ekrixi_world
    PUBLIC ekrixi_core ekrixi_render
    PRIVATE nlohmann_json::nlohmann_json Threads::Threads
)

if(MSVC)
    target_compile_options(ekrixi_world PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi_world PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()

# Inventory, block breaking and the items that drop: game rules with no window
# or GPU, a library so the tests can link it.
add_library(ekrixi_gameplay STATIC
    src/gameplay/break_progress.cpp
    src/gameplay/camera_bob.cpp
    src/gameplay/crafting.cpp
    src/gameplay/drop_world.cpp
    src/gameplay/health.cpp
    src/gameplay/inventory.cpp
    src/gameplay/tree_fall.cpp
)

target_include_directories(ekrixi_gameplay PUBLIC include)
find_package(Jolt CONFIG REQUIRED)

target_link_libraries(ekrixi_gameplay
    PUBLIC ekrixi_world
    PRIVATE Jolt::Jolt
)

if(MSVC)
    target_compile_options(ekrixi_gameplay PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi_gameplay PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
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
    src/player/player.cpp
    src/settings.cpp
    src/ui/hud.cpp
    src/ui/menu.cpp
    src/ui/rml_input.cpp
    src/ui/rml_system.cpp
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
    ekrixi_gameplay
    ekrixi_world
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
