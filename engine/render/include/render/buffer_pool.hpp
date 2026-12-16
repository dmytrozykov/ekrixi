#ifndef EKRIXI_RENDER_BUFFER_POOL_HPP
#define EKRIXI_RENDER_BUFFER_POOL_HPP

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "core/core.hpp"
#include "render/types.hpp"

namespace ekrixi::render
{

class BufferPool;

// A range of 32-bit words in a BufferPool page, which shaders read as a
// storage buffer (see Renderer::drawPulled). Give the range back by
// destroying it, or by uploading nothing into it.
class PooledBuffer
{
public:
    PooledBuffer() = default;
    ~PooledBuffer();

    PooledBuffer(const PooledBuffer&) = delete;
    PooledBuffer& operator=(const PooledBuffer&) = delete;
    PooledBuffer(PooledBuffer&& other) noexcept;
    PooledBuffer& operator=(PooledBuffer&& other) noexcept;

    [[nodiscard]] bool empty() const { return m_count == 0; }

    // Length in words.
    [[nodiscard]] core::U32 size() const { return m_count; }

private:
    friend class BufferPool;
    friend class Renderer;

    void release();

    BufferPool* m_pool = nullptr;
    std::size_t m_page = 0;
    // The page's buffer, copied here so drawing needs no lookup.
    core::U16 m_buffer = kInvalidHandle;
    core::U32 m_first = 0;
    core::U32 m_count = 0;
};

// Keeps the data of many draws in a few large GPU buffers ("pages"), so that
// drawing them doesn't switch buffers. Pages are created as ranges need room
// and kept until the pool is destroyed. Meant for per-draw data that the
// vertex shader pulls from a storage buffer instead of getting vertex
// attributes.
//
// Like every render resource it must be used on the thread that created the
// Renderer and destroyed before it, and it must outlive its ranges. It can't
// move, as its ranges point to it.
class BufferPool
{
public:
    // A page fits `wordsPerPage` words; a range bigger than that gets a page
    // of its own.
    explicit BufferPool(core::U32 wordsPerPage = kDefaultWordsPerPage);
    ~BufferPool();

    BufferPool(const BufferPool&) = delete;
    BufferPool& operator=(const BufferPool&) = delete;
    BufferPool(BufferPool&&) = delete;
    BufferPool& operator=(BufferPool&&) = delete;

    // Replaces the contents of `buffer`, which may belong to another pool or
    // none. Empty `words` just frees the range. Returns false (leaving the
    // buffer empty) on failure.
    bool upload(PooledBuffer& buffer, std::span<const core::U32> words);

    [[nodiscard]] std::size_t pageCount() const { return m_pages.size(); }

    // 8 MiB.
    static constexpr core::U32 kDefaultWordsPerPage = 1U << 21U;

private:
    friend class PooledBuffer;

    struct Page;

    // The page with room for `count` words, created if none has it; nullptr
    // when a new page can't be created. Fills in the buffer's location.
    Page* place(PooledBuffer& buffer, core::U32 count);

    void free(const PooledBuffer& buffer);

    core::U32 m_wordsPerPage;
    std::vector<std::unique_ptr<Page>> m_pages;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_BUFFER_POOL_HPP
