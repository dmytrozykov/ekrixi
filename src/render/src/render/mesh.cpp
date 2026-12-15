#include "render/mesh.hpp"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include <bgfx/bgfx.h>

#include "render/geometry.hpp"

namespace ekrixi::render
{

namespace
{

using core::U16;
using core::U32;

static_assert(kInvalidHandle == bgfx::kInvalidHandle);

// Narrows to 16 bits when the vertex count allows it.
bgfx::IndexBufferHandle createIndexBuffer(std::span<const U32> indices,
                                          std::size_t vertexCount)
{
    if (vertexCount <= detail::kMaxVerticesFor16BitIndices)
    {
        const std::vector<U16> narrow = detail::narrowIndices(indices);
        return bgfx::createIndexBuffer(bgfx::copy(
            narrow.data(), static_cast<U32>(narrow.size() * sizeof(U16))));
    }
    return bgfx::createIndexBuffer(
        bgfx::copy(indices.data(),
                   static_cast<U32>(indices.size() * sizeof(U32))),
        BGFX_BUFFER_INDEX32);
}

} // namespace

Mesh::~Mesh()
{
    destroy();
}

Mesh::Mesh(Mesh&& other) noexcept
    : m_vertexBuffer(std::exchange(other.m_vertexBuffer, kInvalidHandle)),
      m_indexBuffer(std::exchange(other.m_indexBuffer, kInvalidHandle)),
      m_lineIndexBuffer(std::exchange(other.m_lineIndexBuffer, kInvalidHandle)),
      m_indexCount(std::exchange(other.m_indexCount, 0U))
{
}

Mesh& Mesh::operator=(Mesh&& other) noexcept
{
    if (this != &other)
    {
        destroy();
        m_vertexBuffer = std::exchange(other.m_vertexBuffer, kInvalidHandle);
        m_indexBuffer = std::exchange(other.m_indexBuffer, kInvalidHandle);
        m_lineIndexBuffer =
            std::exchange(other.m_lineIndexBuffer, kInvalidHandle);
        m_indexCount = std::exchange(other.m_indexCount, 0U);
    }
    return *this;
}

bool Mesh::uploadBytes(std::span<const std::byte> vertices,
                       const VertexLayout& layout, std::span<const U32> indices)
{
    destroy();
    if (indices.empty())
    {
        return true;
    }

    const std::size_t stride = layout.stride();
    if (stride == 0 || vertices.empty() || vertices.size() % stride != 0)
    {
        return false;
    }

    const bgfx::VertexLayout bgfxLayout = detail::toBgfx(layout);
    if (bgfxLayout.getStride() != stride)
    {
        return false;
    }

    const bgfx::VertexBufferHandle vertexBuffer = bgfx::createVertexBuffer(
        bgfx::copy(vertices.data(), static_cast<U32>(vertices.size())),
        bgfxLayout);

    const std::size_t vertexCount = vertices.size() / stride;
    const bgfx::IndexBufferHandle indexBuffer =
        createIndexBuffer(indices, vertexCount);
    const bgfx::IndexBufferHandle lineIndexBuffer =
        createIndexBuffer(detail::toLineIndices(indices), vertexCount);

    if (!bgfx::isValid(vertexBuffer) || !bgfx::isValid(indexBuffer) ||
        !bgfx::isValid(lineIndexBuffer))
    {
        if (bgfx::isValid(vertexBuffer))
        {
            bgfx::destroy(vertexBuffer);
        }
        if (bgfx::isValid(indexBuffer))
        {
            bgfx::destroy(indexBuffer);
        }
        if (bgfx::isValid(lineIndexBuffer))
        {
            bgfx::destroy(lineIndexBuffer);
        }
        return false;
    }

    m_vertexBuffer = vertexBuffer.idx;
    m_indexBuffer = indexBuffer.idx;
    m_lineIndexBuffer = lineIndexBuffer.idx;
    m_indexCount = static_cast<U32>(indices.size());
    return true;
}

void Mesh::destroy()
{
    if (m_vertexBuffer != kInvalidHandle)
    {
        bgfx::destroy(bgfx::VertexBufferHandle{m_vertexBuffer});
        m_vertexBuffer = kInvalidHandle;
    }
    if (m_indexBuffer != kInvalidHandle)
    {
        bgfx::destroy(bgfx::IndexBufferHandle{m_indexBuffer});
        m_indexBuffer = kInvalidHandle;
    }
    if (m_lineIndexBuffer != kInvalidHandle)
    {
        bgfx::destroy(bgfx::IndexBufferHandle{m_lineIndexBuffer});
        m_lineIndexBuffer = kInvalidHandle;
    }
    m_indexCount = 0;
}

} // namespace ekrixi::render
