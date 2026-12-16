# The RmlUi menus and HUD. Built into the ekrixi executable.
target_sources(ekrixi PRIVATE
    src/ui/hud.cpp
    src/ui/menu.cpp
    src/ui/rml_input.cpp
    src/ui/rml_system.cpp
)

target_include_directories(ekrixi PRIVATE include)
