#ifndef EKRIXI_CORE_TIMING_HPP
#define EKRIXI_CORE_TIMING_HPP

#include <SDL3/SDL.h>

#include "core/types.hpp"

namespace ekrixi::core
{

// Milliseconds since `start`, a value of SDL_GetPerformanceCounter().
[[nodiscard]] inline F64 msSince(U64 start)
{
    return 1000.0 * static_cast<F64>(SDL_GetPerformanceCounter() - start) /
           static_cast<F64>(SDL_GetPerformanceFrequency());
}

} // namespace ekrixi::core

#endif // EKRIXI_CORE_TIMING_HPP
