#ifndef EKRIXI_RENDER_PROFILER_CALLBACK_HPP
#define EKRIXI_RENDER_PROFILER_CALLBACK_HPP

#include <bgfx/bgfx.h>

namespace ekrixi::render::detail
{

// The callback for bgfx::Init. In a Tracy build it turns bgfx's profiler
// scopes into Tracy zones; otherwise it is nullptr, which keeps bgfx's own.
bgfx::CallbackI* profilerCallback();

} // namespace ekrixi::render::detail

#endif // EKRIXI_RENDER_PROFILER_CALLBACK_HPP
