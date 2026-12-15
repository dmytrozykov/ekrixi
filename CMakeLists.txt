cmake_minimum_required(VERSION 3.25)

project(ekrixi VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The in-game debug window. On for every preset except ship.
option(EKRIXI_DEBUG_OVERLAY "Build the ImGui debug overlay" ON)

find_package(SDL3 CONFIG REQUIRED)
find_package(bgfx CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(Shaders)
include(Textures)
include(Data)

# Everything that talks to the graphics API. Depends on nothing else in the
# game: the world and the app use it, never the other way round.
add_library(ekrixi_render STATIC
    src/render/camera.cpp
    src/render/imgui_backend.cpp
    src/render/material.cpp
    src/render/material_property_block.cpp
    src/render/mesh.cpp
    src/render/renderer.cpp
    src/render/shader.cpp
    src/render/texture.cpp
)

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_sources(ekrixi_render PRIVATE src/platform/native_window_win32.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(ekrixi_render PRIVATE src/platform/native_window_macos.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ekrixi_render PRIVATE src/platform/native_window_linux.cpp)
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

ekrixi_compile_shaders(ekrixi_render SHADER_DIR ${CMAKE_SOURCE_DIR}/shaders)

target_include_directories(ekrixi_render PUBLIC include)
target_include_directories(ekrixi_render PRIVATE src)

# bx is public because Camera exposes bx::Vec3; bgfx and bimg stay private.
# imgui is public because the app builds its UI with it directly; Renderer owns
# the context and the frame.
target_link_libraries(ekrixi_render
    PUBLIC bgfx::bx imgui::imgui
    PRIVATE SDL3::SDL3 bgfx::bgfx bgfx::bimg
)

add_executable(ekrixi
    src/main.cpp
    src/controls/free_fly_controller.cpp
    src/controls/input_state.cpp
    src/world/block_registry.cpp
    src/world/chunk.cpp
    src/world/chunk_mesher.cpp
    src/world/chunk_renderer.cpp
)

if(EKRIXI_DEBUG_OVERLAY)
    target_sources(ekrixi PRIVATE src/debug/debug_overlay.cpp)
endif()

ekrixi_compile_textures(ekrixi ASSET_DIR ${CMAKE_SOURCE_DIR}/assets)
ekrixi_copy_data(ekrixi ASSET_DIR ${CMAKE_SOURCE_DIR}/assets)

target_compile_definitions(ekrixi PRIVATE
    EKRIXI_VERSION="${PROJECT_VERSION}"
    EKRIXI_DEBUG_OVERLAY=$<BOOL:${EKRIXI_DEBUG_OVERLAY}>
)

target_link_libraries(ekrixi PRIVATE
    ekrixi_render
    SDL3::SDL3
    nlohmann_json::nlohmann_json
)

foreach(target ekrixi_render ekrixi)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()
