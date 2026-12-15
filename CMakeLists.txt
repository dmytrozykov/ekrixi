cmake_minimum_required(VERSION 3.25)

project(ekrixi VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL3 CONFIG REQUIRED)
find_package(bgfx CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(Shaders)
include(Textures)
include(Data)

add_executable(ekrixi
    src/main.cpp
    src/controls/free_fly_controller.cpp
    src/controls/input_state.cpp
    src/render/block_textures.cpp
    src/render/camera.cpp
    src/render/chunk_mesh.cpp
    src/world/block_registry.cpp
    src/world/chunk.cpp
    src/world/chunk_mesher.cpp
)

ekrixi_compile_shaders(ekrixi SHADER_DIR ${CMAKE_SOURCE_DIR}/shaders)
ekrixi_compile_textures(ekrixi ASSET_DIR ${CMAKE_SOURCE_DIR}/assets)
ekrixi_copy_data(ekrixi ASSET_DIR ${CMAKE_SOURCE_DIR}/assets)

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_sources(ekrixi PRIVATE src/platform/native_window_win32.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(ekrixi PRIVATE src/platform/native_window_macos.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ekrixi PRIVATE src/platform/native_window_linux.cpp)
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

target_include_directories(ekrixi PRIVATE include)

target_compile_definitions(ekrixi PRIVATE EKRIXI_VERSION="${PROJECT_VERSION}")

target_link_libraries(ekrixi PRIVATE
    SDL3::SDL3
    bgfx::bx
    bgfx::bgfx
    bgfx::bimg
    nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(ekrixi PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi PRIVATE -Wall -Wextra -Wpedantic)
endif()
