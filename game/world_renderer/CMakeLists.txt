# How the world is drawn: meshing, and the GPU resources made from the meshes.
add_library(game_world_render STATIC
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

target_include_directories(game_world_render PUBLIC include)
target_link_libraries(game_world_render PUBLIC game_world engine_render)

if(MSVC)
    target_compile_options(game_world_render PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(game_world_render PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
