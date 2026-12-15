#include "render/buffer_pool.hpp"

#include <algorithm>
#include <utility>

#include <bgfx/bgfx.h>

#include "render/range_allocator.hpp"

namespace ekrixi::render
{

namespace
{

using core::U16;
using core::U32;

} // namespace

// One buffer and what's free in it. A dynamic index buffer holds the words:
// bgfx is the only way here to get a buffer that can be updated in ranges and
// that shaders may also read as storage.
struct BufferPool::Page
{
    explicit Page(U32 capacity) : words(capacity) {}

    ~Page()
    {
        if (buffer != kInvalidHandle)
        {
            bgfx::destroy(bgfx::DynamicIndexBufferHandle{buffer});
        }
    }

    Page(const Page&) = delete;
    Page& operator=(const Page&) = delete;
    Page(Page&&) = delete;
    Page& operator=(Page&&) = delete;

    detail::RangeAllocator words;
    U16 buffer = kInvalidHandle;
};

PooledBuffer::~PooledBuffer()
{
    release();
}

PooledBuffer::PooledBuffer(PooledBuffer&& other) noexcept
    : m_pool(std::exchange(other.m_pool, nullptr)),
      m_page(other.m_page),
      m_buffer(std::exchange(other.m_buffer, kInvalidHandle)),
      m_first(other.m_first),
      m_count(std::exchange(other.m_count, 0U))
{
}

PooledBuffer& PooledBuffer::operator=(PooledBuffer&& other) noexcept
{
    if (this != &other)
    {
        release();
        m_pool = std::exchange(other.m_pool, nullptr);
        m_page = other.m_page;
        m_buffer = std::exchange(other.m_buffer, kInvalidHandle);
        m_first = other.m_first;
        m_count = std::exchange(other.m_count, 0U);
    }
    return *this;
}

void PooledBuffer::release()
{
    if (m_pool != nullptr)
    {
        m_pool->free(*this);
    }
    m_pool = nullptr;
    m_buffer = kInvalidHandle;
    m_count = 0;
}

BufferPool::BufferPool(U32 wordsPerPage)
    : m_wordsPerPage(std::max(wordsPerPage, 1U))
{
}

BufferPool::~BufferPool() = default;

bool BufferPool::upload(PooledBuffer& buffer, std::span<const U32> words)
{
    buffer.release();
    if (words.empty())
    {
        return true;
    }

    const Page* page = place(buffer, static_cast<U32>(words.size()));
    if (page == nullptr)
    {
        return false;
    }

    bgfx::update(
        bgfx::DynamicIndexBufferHandle{page->buffer}, buffer.m_first,
        bgfx::copy(words.data(), static_cast<U32>(words.size_bytes())));
    buffer.m_count = static_cast<U32>(words.size());
    return true;
}

BufferPool::Page* BufferPool::place(PooledBuffer& buffer, U32 count)
{
    const auto fill = [&](Page& page, std::size_t index, U32 first)
    {
        buffer.m_pool = this;
        buffer.m_page = index;
        buffer.m_buffer = page.buffer;
        buffer.m_first = first;
        return &page;
    };

    for (std::size_t i = 0; i < m_pages.size(); ++i)
    {
        Page& page = *m_pages[i];
        const U32 first = page.words.allocate(count);
        if (first != detail::RangeAllocator::kFailed)
        {
            return fill(page, i, first);
        }
    }

    // No page has room: a standard one, or one just big enough for a range
    // that wouldn't fit in it.
    const U32 capacity = std::max(m_wordsPerPage, count);
    auto page = std::make_unique<Page>(capacity);
    page->buffer = bgfx::createDynamicIndexBuffer(
                       capacity, BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ)
                       .idx;
    if (page->buffer == kInvalidHandle)
    {
        return nullptr;
    }

    const U32 first = page->words.allocate(count);
    m_pages.push_back(std::move(page));
    return fill(*m_pages.back(), m_pages.size() - 1, first);
}

void BufferPool::free(const PooledBuffer& buffer)
{
    m_pages.at(buffer.m_page)->words.free(buffer.m_first, buffer.m_count);
}

} // namespace ekrixi::render
