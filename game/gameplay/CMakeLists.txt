# The game rules: inventory, crafting, block breaking, health, dropped items
# (simulated with Jolt). CPU only.
add_library(gameplay STATIC
    src/gameplay/break_progress.cpp
    src/gameplay/camera_bob.cpp
    src/gameplay/crafting.cpp
    src/gameplay/drop_world.cpp
    src/gameplay/health.cpp
    src/gameplay/inventory.cpp
    src/gameplay/tree_fall.cpp
)

target_include_directories(gameplay PUBLIC include)
target_link_libraries(gameplay PUBLIC game_world PRIVATE engine_physics)

if(MSVC)
    target_compile_options(gameplay PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(gameplay PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
