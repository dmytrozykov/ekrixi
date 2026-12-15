#ifndef EKRIXI_RENDER_EMBEDDED_SHADERS_HPP
#define EKRIXI_RENDER_EMBEDDED_SHADERS_HPP

#include <bgfx/embedded_shader.h>

namespace ekrixi::render::detail
{

// Every shader in shaders/, compiled into the executable. The array ends with
// BGFX_EMBEDDED_SHADER_END(). Defined in embedded_shaders.cpp, which CMake
// generates (see cmake/Shaders.cmake).
const bgfx::EmbeddedShader* embeddedShaders();

} // namespace ekrixi::render::detail

#endif // EKRIXI_RENDER_EMBEDDED_SHADERS_HPP
