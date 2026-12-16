# Jolt Physics and its process-wide setup. Jolt is public: its users build
# their simulations with its types directly.
find_package(Jolt CONFIG REQUIRED)

add_library(engine_physics STATIC
    src/physics/jolt_runtime.cpp
)

target_include_directories(engine_physics PUBLIC include)
target_link_libraries(engine_physics PUBLIC Jolt::Jolt)

if(MSVC)
    target_compile_options(engine_physics PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(engine_physics PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
