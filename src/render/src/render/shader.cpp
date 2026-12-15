#include "render/shader.hpp"

#include <string>
#include <utility>

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>

#include "render/embedded_shaders.hpp"

namespace ekrixi::render
{

static_assert(kInvalidHandle == bgfx::kInvalidHandle);

Shader::~Shader()
{
    destroy();
}

Shader::Shader(Shader&& other) noexcept
    : m_program(std::exchange(other.m_program, kInvalidHandle))
{
}

Shader& Shader::operator=(Shader&& other) noexcept
{
    if (this != &other)
    {
        destroy();
        m_program = std::exchange(other.m_program, kInvalidHandle);
    }
    return *this;
}

Shader Shader::load(std::string_view name)
{
    const std::string vertexName = "vs_" + std::string(name);
    const std::string fragmentName = "fs_" + std::string(name);

    const bgfx::RendererType::Enum rendererType = bgfx::getRendererType();
    const bgfx::ShaderHandle vertex = bgfx::createEmbeddedShader(
        detail::embeddedShaders(), rendererType, vertexName.c_str());
    const bgfx::ShaderHandle fragment = bgfx::createEmbeddedShader(
        detail::embeddedShaders(), rendererType, fragmentName.c_str());

    if (!bgfx::isValid(vertex) || !bgfx::isValid(fragment))
    {
        SDL_Log("Failed to create shader %s for %s", std::string(name).c_str(),
                bgfx::getRendererName(rendererType));
        if (bgfx::isValid(vertex))
        {
            bgfx::destroy(vertex);
        }
        if (bgfx::isValid(fragment))
        {
            bgfx::destroy(fragment);
        }
        return {};
    }

    Shader shader;
    // The program takes over the two shaders.
    shader.m_program = bgfx::createProgram(vertex, fragment, true).idx;
    return shader;
}

void Shader::destroy()
{
    if (m_program != kInvalidHandle)
    {
        bgfx::destroy(bgfx::ProgramHandle{m_program});
        m_program = kInvalidHandle;
    }
}

} // namespace ekrixi::render
