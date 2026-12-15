#include "render/chunk_mesh.hpp"

#include <array>
#include <cstddef>

#include <bx/math.h>

namespace ekrixi::render
{

namespace
{

using core::F32;
using core::U32;

// Must match world::ChunkVertex and the chunk shaders.
const bgfx::VertexLayout& chunkLayout()
{
    static const bgfx::VertexLayout kLayout = []
    {
        bgfx::VertexLayout built;
        built.begin()
            .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::TexCoord0, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
            .end();
        return built;
    }();
    return kLayout;
}

static_assert(sizeof(world::ChunkVertex) == 28,
              "ChunkVertex must be tightly packed to match the vertex layout");

} // namespace

ChunkMesh::~ChunkMesh()
{
    destroy();
}

void ChunkMesh::upload(const world::ChunkMeshData& data)
{
    destroy();
    if (data.indices.empty())
    {
        return;
    }

    m_vertices = bgfx::createVertexBuffer(
        bgfx::copy(data.vertices.data(),
                   static_cast<U32>(data.vertices.size() *
                                    sizeof(world::ChunkVertex))),
        chunkLayout());
    // Merged quads on a 32^3 chunk can exceed 65535 vertices.
    m_indices = bgfx::createIndexBuffer(
        bgfx::copy(data.indices.data(),
                   static_cast<U32>(data.indices.size() * sizeof(U32))),
        BGFX_BUFFER_INDEX32);
    m_indexCount = static_cast<U32>(data.indices.size());
}

void ChunkMesh::submit(bgfx::ViewId view, bgfx::ProgramHandle program,
                       bgfx::UniformHandle sampler, bgfx::TextureHandle texture,
                       core::U64 state, const world::ChunkPos& position) const
{
    if (empty())
    {
        return;
    }

    std::array<F32, 16> model{};
    bx::mtxTranslate(model.data(),
                     static_cast<F32>(position.x * world::kChunkSize),
                     static_cast<F32>(position.y * world::kChunkSize),
                     static_cast<F32>(position.z * world::kChunkSize));
    bgfx::setTransform(model.data());
    bgfx::setVertexBuffer(0, m_vertices);
    bgfx::setIndexBuffer(m_indices);
    bgfx::setTexture(0, sampler, texture);
    bgfx::setState(state);
    bgfx::submit(view, program);
}

void ChunkMesh::destroy()
{
    if (bgfx::isValid(m_vertices))
    {
        bgfx::destroy(m_vertices);
        m_vertices = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_indices))
    {
        bgfx::destroy(m_indices);
        m_indices = BGFX_INVALID_HANDLE;
    }
    m_indexCount = 0;
}

} // namespace ekrixi::render
