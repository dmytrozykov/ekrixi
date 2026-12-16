# Types, the SDL-backed platform layer (window, application loop, entry point
# contract) and input controls. Knows nothing about rendering.
# BS::thread_pool is a single header; its vcpkg port has no CMake config.
find_path(BS_THREAD_POOL_INCLUDE_DIR "BS_thread_pool.hpp" REQUIRED)
find_package(Threads REQUIRED)

add_library(ekrixi_core STATIC
    src/controls/free_fly_controller.cpp
    src/controls/input_state.cpp
    src/controls/mouse_capture.cpp
    src/controls/walk_controller.cpp
    src/core/application.cpp
    src/core/job_pool.cpp
    src/platform/window.cpp
)

target_include_directories(ekrixi_core PUBLIC include)
target_include_directories(ekrixi_core PRIVATE ${BS_THREAD_POOL_INCLUDE_DIR})
target_link_libraries(ekrixi_core PUBLIC SDL3::SDL3 PRIVATE Threads::Threads)

if(MSVC)
    target_compile_options(ekrixi_core PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(ekrixi_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
