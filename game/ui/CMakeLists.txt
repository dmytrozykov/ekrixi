# The RmlUi menus and HUD. They read the game's state and queue commands for
# the app, which they know nothing about.
add_library(game_ui STATIC
    src/ui/hud.cpp
    src/ui/menu.cpp
    src/ui/rml_input.cpp
    src/ui/rml_system.cpp
)

target_include_directories(game_ui PUBLIC include)
target_link_libraries(game_ui PUBLIC
    game_settings
    gameplay
    game_world
    game_content
    engine_render
    RmlUi::RmlUi
)
target_compile_definitions(game_ui PRIVATE EKRIXI_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(game_ui PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(game_ui PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
