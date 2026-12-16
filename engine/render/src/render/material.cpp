#include "render/material.hpp"

#include <algorithm>
#include <utility>

#include <bgfx/bgfx.h>

namespace ekrixi::render
{

namespace
{

core::U16 createUniform(const std::string& name, bgfx::UniformType::Enum type)
{
    return bgfx::createUniform(name.c_str(), type).idx;
}

// Unique across materials, so that one material taking another's place (by
// move-assignment) never looks unchanged. Render resources live on one thread.
core::U32 nextRevision()
{
    static core::U32 counter = 0;
    return ++counter;
}

} // namespace

Material::~Material()
{
    release();
}

Material::Material(Material&& other) noexcept
    : m_shader(std::exchange(other.m_shader, nullptr)),
      m_state(other.m_state),
      m_revision(other.m_revision),
      m_textures(std::move(other.m_textures)),
      m_vectors(std::move(other.m_vectors))
{
    other.m_textures.clear();
    other.m_vectors.clear();
}

Material& Material::operator=(Material&& other) noexcept
{
    if (this != &other)
    {
        release();
        m_shader = std::exchange(other.m_shader, nullptr);
        m_state = other.m_state;
        m_revision = nextRevision();
        m_textures = std::move(other.m_textures);
        m_vectors = std::move(other.m_vectors);
        other.m_textures.clear();
        other.m_vectors.clear();
    }
    return *this;
}

void Material::setTexture(std::string_view name, const Texture& texture)
{
    m_revision = nextRevision();
    const auto existing =
        std::ranges::find(m_textures, name, &TextureSlot::name);
    if (existing != m_textures.end())
    {
        existing->texture = &texture;
        return;
    }

    std::string owned(name);
    const core::U16 uniform = createUniform(owned, bgfx::UniformType::Sampler);
    m_textures.push_back({std::move(owned), uniform, &texture});
}

void Material::setVector(std::string_view name, const Vec4& value)
{
    m_revision = nextRevision();
    const auto existing =
        std::ranges::find(m_vectors, name, &VectorParam::name);
    if (existing != m_vectors.end())
    {
        existing->value = value;
        return;
    }

    std::string owned(name);
    const core::U16 uniform = createUniform(owned, bgfx::UniformType::Vec4);
    m_vectors.push_back({std::move(owned), uniform, value});
}

void Material::setState(const RenderState& state)
{
    m_state = state;
    m_revision = nextRevision();
}

void Material::release()
{
    for (const TextureSlot& slot : m_textures)
    {
        if (slot.uniform != kInvalidHandle)
        {
            bgfx::destroy(bgfx::UniformHandle{slot.uniform});
        }
    }
    for (const VectorParam& param : m_vectors)
    {
        if (param.uniform != kInvalidHandle)
        {
            bgfx::destroy(bgfx::UniformHandle{param.uniform});
        }
    }
    m_textures.clear();
    m_vectors.clear();
}

} // namespace ekrixi::render
