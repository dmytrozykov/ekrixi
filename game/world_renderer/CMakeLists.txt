# How the world is drawn: meshing, and the GPU resources made from the meshes.
add_library(game_world_renderer STATIC
    src/world_renderer/block_renderer.cpp
    src/world_renderer/chunk_mesh_queue.cpp
    src/world_renderer/chunk_mesher.cpp
    src/world_renderer/chunk_renderer.cpp
    src/world_renderer/crown_packing.cpp
    src/world_renderer/lod_selection.cpp
    src/world_renderer/particle_renderer.cpp
    src/world_renderer/terrain_lod_queue.cpp
    src/world_renderer/terrain_lod_renderer.cpp
    src/world_renderer/vegetation_renderer.cpp
    src/world_renderer/world_render_resources.cpp
    src/world_renderer/world_render_system.cpp
)

ekrixi_compile_shaders(game_world_renderer
    SHADER_DIR ${CMAKE_SOURCE_DIR}/shaders
    NAMESPACE ekrixi::world_renderer FUNCTION worldShaders)

target_include_directories(game_world_renderer PUBLIC include)
# bgfx only for the generated shader table; the sources go through
# engine_render.
target_link_libraries(game_world_renderer
    PUBLIC game_world engine_render
    PRIVATE bgfx::bgfx ekrixi_tracy)

if(MSVC)
    target_compile_options(game_world_renderer PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(game_world_renderer PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
