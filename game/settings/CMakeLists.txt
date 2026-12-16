# The player's options and key bindings, shared by the UI and the game.
add_library(game_settings STATIC
    src/settings/settings.cpp
)

target_include_directories(game_settings PUBLIC include)
target_link_libraries(game_settings
    PUBLIC engine_core game_world_renderer
    PRIVATE nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(game_settings PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(game_settings PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
