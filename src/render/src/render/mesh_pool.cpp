#include "render/mesh_pool.hpp"

#include <algorithm>
#include <utility>

#include <bgfx/bgfx.h>

#include "render/geometry.hpp"
#include "render/range_allocator.hpp"

namespace ekrixi::render
{

namespace
{

using core::U16;
using core::U32;

// Room for the index buffer, per vertex of the page. A quad is 4 vertices,
// 6 triangle indices and 12 line indices: 4.5 per vertex.
constexpr U32 kIndicesPerVertex = 5;

} // namespace

// One pair of shared buffers and what's free in them. Indices are 16-bit
// unless the page is for meshes with more vertices than that reaches.
struct MeshPool::Page
{
    Page(U32 vertexCapacity, U32 indexCapacity, bool wide)
        : vertices(vertexCapacity), indices(indexCapacity), wideIndices(wide)
    {
    }

    ~Page()
    {
        if (vertexBuffer != kInvalidHandle)
        {
            bgfx::destroy(bgfx::DynamicVertexBufferHandle{vertexBuffer});
        }
        if (indexBuffer != kInvalidHandle)
        {
            bgfx::destroy(bgfx::DynamicIndexBufferHandle{indexBuffer});
        }
    }

    Page(const Page&) = delete;
    Page& operator=(const Page&) = delete;
    Page(Page&&) = delete;
    Page& operator=(Page&&) = delete;

    detail::RangeAllocator vertices;
    detail::RangeAllocator indices;
    bool wideIndices;
    U16 vertexBuffer = kInvalidHandle;
    U16 indexBuffer = kInvalidHandle;
};

PooledMesh::~PooledMesh()
{
    release();
}

PooledMesh::PooledMesh(PooledMesh&& other) noexcept
    : m_pool(std::exchange(other.m_pool, nullptr)),
      m_page(other.m_page),
      m_vertexBuffer(std::exchange(other.m_vertexBuffer, kInvalidHandle)),
      m_indexBuffer(std::exchange(other.m_indexBuffer, kInvalidHandle)),
      m_firstVertex(other.m_firstVertex),
      m_vertexCount(std::exchange(other.m_vertexCount, 0U)),
      m_firstIndex(other.m_firstIndex),
      m_indexCount(std::exchange(other.m_indexCount, 0U))
{
}

PooledMesh& PooledMesh::operator=(PooledMesh&& other) noexcept
{
    if (this != &other)
    {
        release();
        m_pool = std::exchange(other.m_pool, nullptr);
        m_page = other.m_page;
        m_vertexBuffer = std::exchange(other.m_vertexBuffer, kInvalidHandle);
        m_indexBuffer = std::exchange(other.m_indexBuffer, kInvalidHandle);
        m_firstVertex = other.m_firstVertex;
        m_vertexCount = std::exchange(other.m_vertexCount, 0U);
        m_firstIndex = other.m_firstIndex;
        m_indexCount = std::exchange(other.m_indexCount, 0U);
    }
    return *this;
}

void PooledMesh::release()
{
    if (m_pool != nullptr)
    {
        m_pool->free(*this);
    }
    m_pool = nullptr;
    m_vertexBuffer = kInvalidHandle;
    m_indexBuffer = kInvalidHandle;
    m_vertexCount = 0;
    m_indexCount = 0;
}

MeshPool::MeshPool(VertexLayout layout, U32 verticesPerPage)
    : m_layout(std::move(layout)),
      m_verticesPerPage(std::max(verticesPerPage, 1U))
{
}

MeshPool::~MeshPool() = default;

bool MeshPool::uploadBytes(PooledMesh& mesh,
                           std::span<const std::byte> vertices,
                           std::span<const U32> indices)
{
    mesh.release();
    if (indices.empty())
    {
        return true;
    }

    // Whole triangles only: free() relies on the edges being twice as many.
    const std::size_t stride = m_layout.stride();
    if (stride == 0 || vertices.empty() || vertices.size() % stride != 0 ||
        indices.size() % 3 != 0)
    {
        return false;
    }

    const std::size_t vertexCount = vertices.size() / stride;
    // Triangles, then their edges for wireframe, in one range.
    std::vector<U32> allIndices(indices.begin(), indices.end());
    const std::vector<U32> lines = detail::toLineIndices(indices);
    allIndices.insert(allIndices.end(), lines.begin(), lines.end());

    const bool wide = vertexCount > detail::kMaxVerticesFor16BitIndices;
    const Page* page = place(mesh, static_cast<U32>(vertexCount),
                             static_cast<U32>(allIndices.size()), wide);
    if (page == nullptr)
    {
        return false;
    }

    bgfx::update(
        bgfx::DynamicVertexBufferHandle{page->vertexBuffer}, mesh.m_firstVertex,
        bgfx::copy(vertices.data(), static_cast<U32>(vertices.size())));
    if (wide)
    {
        bgfx::update(
            bgfx::DynamicIndexBufferHandle{page->indexBuffer},
            mesh.m_firstIndex,
            bgfx::copy(allIndices.data(),
                       static_cast<U32>(allIndices.size() * sizeof(U32))));
    }
    else
    {
        const std::vector<U16> narrow = detail::narrowIndices(allIndices);
        bgfx::update(bgfx::DynamicIndexBufferHandle{page->indexBuffer},
                     mesh.m_firstIndex,
                     bgfx::copy(narrow.data(),
                                static_cast<U32>(narrow.size() * sizeof(U16))));
    }

    mesh.m_vertexCount = static_cast<U32>(vertexCount);
    mesh.m_indexCount = static_cast<U32>(indices.size());
    return true;
}

MeshPool::Page* MeshPool::place(PooledMesh& mesh, U32 vertexCount,
                                U32 indexCount, bool wideIndices)
{
    const auto fill =
        [&](Page& page, std::size_t index, U32 firstVertex, U32 firstIndex)
    {
        mesh.m_pool = this;
        mesh.m_page = index;
        mesh.m_vertexBuffer = page.vertexBuffer;
        mesh.m_indexBuffer = page.indexBuffer;
        mesh.m_firstVertex = firstVertex;
        mesh.m_firstIndex = firstIndex;
        return &page;
    };

    for (std::size_t i = 0; i < m_pages.size(); ++i)
    {
        Page& page = *m_pages[i];
        if (page.wideIndices != wideIndices)
        {
            continue;
        }
        const U32 firstVertex = page.vertices.allocate(vertexCount);
        if (firstVertex == detail::RangeAllocator::kFailed)
        {
            continue;
        }
        const U32 firstIndex = page.indices.allocate(indexCount);
        if (firstIndex == detail::RangeAllocator::kFailed)
        {
            page.vertices.free(firstVertex, vertexCount);
            continue;
        }
        return fill(page, i, firstVertex, firstIndex);
    }

    // No page has room: a standard one, or one just big enough for a mesh
    // that wouldn't fit in it.
    const U32 vertexCapacity = std::max(m_verticesPerPage, vertexCount);
    const U32 indexCapacity =
        std::max(m_verticesPerPage * kIndicesPerVertex, indexCount);
    auto page =
        std::make_unique<Page>(vertexCapacity, indexCapacity, wideIndices);
    page->vertexBuffer = bgfx::createDynamicVertexBuffer(
                             vertexCapacity, detail::toBgfx(m_layout))
                             .idx;
    page->indexBuffer =
        bgfx::createDynamicIndexBuffer(
            indexCapacity, wideIndices ? BGFX_BUFFER_INDEX32 : BGFX_BUFFER_NONE)
            .idx;
    if (page->vertexBuffer == kInvalidHandle ||
        page->indexBuffer == kInvalidHandle)
    {
        return nullptr; // the Page's destructor frees whichever was made
    }

    const U32 firstVertex = page->vertices.allocate(vertexCount);
    const U32 firstIndex = page->indices.allocate(indexCount);
    m_pages.push_back(std::move(page));
    return fill(*m_pages.back(), m_pages.size() - 1, firstVertex, firstIndex);
}

void MeshPool::free(const PooledMesh& mesh)
{
    Page& page = *m_pages.at(mesh.m_page);
    page.vertices.free(mesh.m_firstVertex, mesh.m_vertexCount);
    // The wireframe edges follow the triangles: twice as many indices.
    page.indices.free(mesh.m_firstIndex, mesh.m_indexCount * 3);
}

} // namespace ekrixi::render
