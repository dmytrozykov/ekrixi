# Unit tests for the code that needs no window or GPU.
find_package(Catch2 3 CONFIG REQUIRED)

add_executable(ekrixi_tests
    basic_generator_test.cpp
    block_registry_test.cpp
    break_progress_test.cpp
    camera_bob_test.cpp
    cpu_budget_test.cpp
    crafting_test.cpp
    depth_pyramid_test.cpp
    chunk_mesher_test.cpp
    drop_world_test.cpp
    chunk_test.cpp
    flat_generator_test.cpp
    frustum_test.cpp
    graphics_settings_test.cpp
    health_test.cpp
    key_bindings_test.cpp
    inventory_test.cpp
    job_system_test.cpp
    lod_selection_test.cpp
    lod_settings_test.cpp
    noise_test.cpp
    particle_system_test.cpp
    range_allocator_test.cpp
    tree_crown_test.cpp
    tree_fall_test.cpp
    world_streaming_test.cpp
)

# RangeAllocator is private to the renderer.
target_include_directories(ekrixi_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/render/src)
target_link_libraries(ekrixi_tests PRIVATE game_world_renderer game_settings gameplay Catch2::Catch2WithMain)

# Keeps the tests out of the game's directory. Fixtures are found next to the
# executable, like the game's assets.
set_target_properties(ekrixi_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

file(GLOB fixtures CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/blocks/*.json)
foreach(fixture ${fixtures})
    get_filename_component(name ${fixture} NAME)
    configure_file(${fixture} ${CMAKE_BINARY_DIR}/tests/fixtures/blocks/${name} COPYONLY)
endforeach()

if(MSVC)
    target_compile_options(ekrixi_tests PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi_tests PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()

include(Catch)
catch_discover_tests(ekrixi_tests)
