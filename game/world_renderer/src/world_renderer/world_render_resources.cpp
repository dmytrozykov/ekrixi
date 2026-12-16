#include "world_renderer/world_render_resources.hpp"

#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "world_renderer/world_shaders.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

bool WorldRenderResources::init(const BlockRegistry& registry)
{
    if (!render::Renderer::supportsPulling())
    {
        SDL_Log("Chunk rendering needs vertex pulling (storage buffers and "
                "gl_VertexID in vertex shaders), which this device lacks");
        return false;
    }

    m_chunkShader = render::Shader::load(worldShaders(), "chunk");
    m_hexShader = render::Shader::load(worldShaders(), "hex");
    m_waterShader = render::Shader::load(worldShaders(), "water");
    m_debrisShader = render::Shader::load(worldShaders(), "debris");
    if (!m_chunkShader.valid() || !m_hexShader.valid() ||
        !m_waterShader.valid() || !m_debrisShader.valid())
    {
        return false;
    }

    // Layer 0 has no file: it is the "missing texture" checker.
    std::vector<std::string> paths{""};
    for (const std::string& name : registry.textureNames())
    {
        paths.push_back("assets/textures/blocks/" + name + ".ktx");
    }
    // The crack pictures follow the block textures in the array.
    m_firstCrackLayer = static_cast<core::U32>(paths.size());
    for (int stage = 0; stage < kCrackStages; ++stage)
    {
        paths.push_back("assets/textures/blocks/crack_" +
                        std::to_string(stage) + ".ktx");
    }
    m_textures =
        render::Texture::loadArray(paths, render::TextureFilter::Point);
    return m_textures.valid();
}

} // namespace ekrixi::world_renderer
