#ifndef EKRIXI_RENDER_SHADER_HPP
#define EKRIXI_RENDER_SHADER_HPP

#include <string_view>

#include "render/types.hpp"

namespace ekrixi::render
{

// A vertex + fragment program. Shaders are compiled into the executable at
// build time from shaders/vs_<name>.sc and shaders/fs_<name>.sc (see
// cmake/Shaders.cmake). Like every render resource it must be used on the
// thread that created the Renderer and destroyed before the Renderer.
class Shader
{
public:
    Shader() = default;
    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    // Creates the program for the active graphics API. Empty if there is no
    // such shader or it wasn't built for this API.
    [[nodiscard]] static Shader load(std::string_view name);

    void destroy();

    [[nodiscard]] bool valid() const { return m_program != kInvalidHandle; }

private:
    friend class Renderer;
    friend class ImGuiBackend;
    friend class RmlRenderer;

    core::U16 m_program = kInvalidHandle;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_SHADER_HPP
