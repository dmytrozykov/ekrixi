# Everything that talks to the graphics API. Depends only on core: the world
# and the app use it, never the other way round.
add_library(engine_render STATIC
    src/render/buffer_pool.cpp
    src/render/camera.cpp
    src/render/depth_pyramid.cpp
    src/render/frustum.cpp
    src/render/geometry.cpp
    src/render/imgui_backend.cpp
    src/render/material.cpp
    src/render/material_property_block.cpp
    src/render/mesh.cpp
    src/render/occlusion_pass.cpp
    src/render/particle_system.cpp
    src/render/profiler_callback.cpp
    src/render/range_allocator.cpp
    src/render/renderer.cpp
    src/render/rml_renderer.cpp
    src/render/shader.cpp
    src/render/texture.cpp
)

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_sources(engine_render PRIVATE src/render/native_window_win32.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(engine_render PRIVATE src/render/native_window_macos.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(engine_render PRIVATE src/render/native_window_linux.cpp)
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

ekrixi_compile_shaders(engine_render
    SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders
    NAMESPACE ekrixi::render::detail FUNCTION engineShaders)

target_include_directories(engine_render PUBLIC include)
target_include_directories(engine_render PRIVATE src)

# bx is public because Camera exposes bx::Vec3; bgfx and bimg stay private.
# imgui is public because the app builds its UI with it directly; Renderer owns
# the context and the frame. RmlUi is public because RmlRenderer is an
# Rml::RenderInterface that the app hands to its Rml context.
target_link_libraries(engine_render
    PUBLIC engine_core bgfx::bx imgui::imgui RmlUi::RmlUi
    PRIVATE bgfx::bgfx bgfx::bimg ekrixi_tracy
)

if(MSVC)
    target_compile_options(engine_render PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(engine_render PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
