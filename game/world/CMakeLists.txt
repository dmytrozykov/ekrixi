# The voxel world: chunks, generation and streaming. CPU data only.
add_library(game_world STATIC
    src/world/basic_generator.cpp
    src/world/chunk.cpp
    src/world/flat_generator.cpp
    src/world/lod_tile.cpp
    src/world/noise.cpp
    src/world/raycast.cpp
    src/world/tree_crown.cpp
    src/world/world.cpp
    src/world/world_generator.cpp
)

target_include_directories(game_world PUBLIC include)
target_link_libraries(game_world
    PUBLIC game_content engine_jobs bgfx::bx
    PRIVATE ekrixi_tracy)

if(MSVC)
    target_compile_options(game_world PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(game_world PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
