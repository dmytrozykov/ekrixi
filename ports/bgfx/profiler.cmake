# Included after bgfx.cmake's project() when the profiler feature is on.
# bgfx.cmake has no option for BGFX_CONFIG_PROFILER, so define it for bx, bimg
# and bgfx alike.
add_compile_definitions(BGFX_CONFIG_PROFILER=1)
