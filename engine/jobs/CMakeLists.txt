# The worker threads everything that works in the background shares.
find_package(Threads REQUIRED)

add_library(engine_jobs STATIC
    src/jobs/cpu_budget.cpp
    src/jobs/job_system.cpp
)

target_include_directories(engine_jobs PUBLIC include)
target_link_libraries(engine_jobs PUBLIC Threads::Threads PRIVATE ekrixi_tracy)

if(MSVC)
    target_compile_options(engine_jobs PRIVATE /W4 /Zc:__cplusplus /Zc:preprocessor)
else()
    target_compile_options(engine_jobs PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()
