# The worker threads everything that works in the background shares.
# BS::thread_pool is a single header; its vcpkg port has no CMake config.
find_path(BS_THREAD_POOL_INCLUDE_DIR "BS_thread_pool.hpp" REQUIRED)
find_package(Threads REQUIRED)

add_library(engine_jobs STATIC
    src/jobs/job_pool.cpp
)

target_include_directories(engine_jobs PUBLIC include)
target_include_directories(engine_jobs PRIVATE ${BS_THREAD_POOL_INCLUDE_DIR})
target_link_libraries(engine_jobs PRIVATE Threads::Threads)

if(MSVC)
    target_compile_options(engine_jobs PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(engine_jobs PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
