cmake_minimum_required(VERSION 3.25)

project(ekrixi VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Assets are cooked into <build>/assets and found next to the executable, so
# keep the executable at the top of the build tree.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# The in-game debug window. On for every preset except ship.
option(EKRIXI_DEBUG_OVERLAY "Build the ImGui debug overlay" ON)

# Frame profiler instrumentation. On for the profile preset.
option(EKRIXI_TRACY "Instrument with the Tracy profiler" OFF)

find_package(SDL3 CONFIG REQUIRED)
find_package(bgfx CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(RmlUi CONFIG REQUIRED)
find_package(Tracy CONFIG REQUIRED)

# What instrumented targets link. Without EKRIXI_TRACY it is the headers only,
# so every Tracy macro expands to nothing and the client is not linked.
add_library(ekrixi_tracy INTERFACE)
if(EKRIXI_TRACY)
    target_link_libraries(ekrixi_tracy INTERFACE Tracy::TracyClient)
else()
    target_include_directories(ekrixi_tracy SYSTEM INTERFACE
        $<TARGET_PROPERTY:Tracy::TracyClient,INTERFACE_INCLUDE_DIRECTORIES>)
endif()

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(Shaders)
include(Textures)
include(Data)

# Layering, lowest first. The engine knows nothing about the game.
add_subdirectory(engine/core)
add_subdirectory(engine/jobs)
add_subdirectory(engine/physics)
add_subdirectory(engine/render)
add_subdirectory(game/content)
add_subdirectory(game/world)
add_subdirectory(game/gameplay)
add_subdirectory(game/world_renderer)
add_subdirectory(game/settings)
add_subdirectory(game/ui)
add_subdirectory(game/app)

# Defines BUILD_TESTING, on by default.
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
