# Types, the SDL-backed platform layer (window, application loop, entry point
# contract) and input controls. Knows nothing about rendering.
add_library(engine_core STATIC
    src/controls/free_fly_controller.cpp
    src/controls/input_state.cpp
    src/controls/mouse_capture.cpp
    src/controls/walk_controller.cpp
    src/core/application.cpp
    src/platform/window.cpp
)

target_include_directories(engine_core PUBLIC include)
target_link_libraries(engine_core PUBLIC SDL3::SDL3 PRIVATE ekrixi_tracy)

if(MSVC)
    target_compile_options(engine_core PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(engine_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
