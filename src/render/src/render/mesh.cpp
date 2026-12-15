#include "render/mesh.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include <bgfx/bgfx.h>

namespace ekrixi::render
{

namespace
{

using core::U16;
using core::U32;

static_assert(kInvalidHandle == bgfx::kInvalidHandle);

// Index buffers hold 16-bit indices unless the vertices don't fit.
constexpr std::size_t kMaxVerticesFor16BitIndices = 65536;

bgfx::Attrib::Enum toBgfx(VertexAttribute attribute)
{
    switch (attribute)
    {
    case VertexAttribute::Position:
        return bgfx::Attrib::Position;
    case VertexAttribute::Normal:
        return bgfx::Attrib::Normal;
    case VertexAttribute::Color0:
        return bgfx::Attrib::Color0;
    case VertexAttribute::Color1:
        return bgfx::Attrib::Color1;
    case VertexAttribute::TexCoord0:
        return bgfx::Attrib::TexCoord0;
    case VertexAttribute::TexCoord1:
        return bgfx::Attrib::TexCoord1;
    case VertexAttribute::TexCoord2:
        return bgfx::Attrib::TexCoord2;
    case VertexAttribute::TexCoord3:
        return bgfx::Attrib::TexCoord3;
    }
    return bgfx::Attrib::Position;
}

bgfx::AttribType::Enum toBgfx(AttributeType type)
{
    switch (type)
    {
    case AttributeType::U8:
        return bgfx::AttribType::Uint8;
    case AttributeType::I16:
        return bgfx::AttribType::Int16;
    case AttributeType::F32:
        return bgfx::AttribType::Float;
    }
    return bgfx::AttribType::Float;
}

bgfx::VertexLayout toBgfx(const VertexLayout& layout)
{
    bgfx::VertexLayout built;
    built.begin();
    for (const VertexLayout::Element& element : layout.elements())
    {
        built.add(toBgfx(element.attribute), element.count,
                  toBgfx(element.type), element.normalized);
    }
    built.end();
    return built;
}

// Narrows to 16 bits when the vertex count allows it.
bgfx::IndexBufferHandle createIndexBuffer(std::span<const U32> indices,
                                          std::size_t vertexCount)
{
    if (vertexCount <= kMaxVerticesFor16BitIndices)
    {
        std::vector<U16> narrow(indices.size());
        std::ranges::transform(indices, narrow.begin(), [](U32 index)
                               { return static_cast<U16>(index); });
        return bgfx::createIndexBuffer(bgfx::copy(
            narrow.data(), static_cast<U32>(narrow.size() * sizeof(U16))));
    }
    return bgfx::createIndexBuffer(
        bgfx::copy(indices.data(),
                   static_cast<U32>(indices.size() * sizeof(U32))),
        BGFX_BUFFER_INDEX32);
}

// The three edges of every triangle, as line pairs, for wireframe drawing.
std::vector<U32> toLineIndices(std::span<const U32> triangles)
{
    std::vector<U32> lines;
    lines.reserve(triangles.size() * 2);
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3)
    {
        for (std::size_t edge = 0; edge < 3; ++edge)
        {
            lines.push_back(triangles[i + edge]);
            lines.push_back(triangles[i + ((edge + 1) % 3)]);
        }
    }
    return lines;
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

    const bgfx::VertexLayout bgfxLayout = toBgfx(layout);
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
        createIndexBuffer(toLineIndices(indices), vertexCount);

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
