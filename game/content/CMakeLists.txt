# What the game is made of, loaded from data files: block and item
# definitions and their registries.
add_library(game_content STATIC
    src/content/block_registry.cpp
)

target_include_directories(game_content PUBLIC include)
target_link_libraries(game_content
    PUBLIC engine_core
    PRIVATE nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(game_content PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(game_content PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
