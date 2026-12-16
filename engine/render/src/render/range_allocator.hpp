#ifndef EKRIXI_RENDER_RANGE_ALLOCATOR_HPP
#define EKRIXI_RENDER_RANGE_ALLOCATOR_HPP

#include <map>

#include "core/core.hpp"

namespace ekrixi::render::detail
{

// Hands out ranges of [0, capacity), in whatever unit the caller counts
// (vertices, indices). Best fit; freed neighbours merge back into one range.
class RangeAllocator
{
public:
    static constexpr core::U32 kFailed = ~core::U32{0};

    explicit RangeAllocator(core::U32 capacity);

    // The start of `count` free units, or kFailed if no free range is that
    // long. `count` must not be 0.
    [[nodiscard]] core::U32 allocate(core::U32 count);

    // Returns a range that allocate() gave out.
    void free(core::U32 offset, core::U32 count);

    [[nodiscard]] core::U32 capacity() const { return m_capacity; }

    // Nothing is allocated.
    [[nodiscard]] bool unused() const;

private:
    core::U32 m_capacity;
    // Free ranges: offset -> length. Never two adjacent ones.
    std::map<core::U32, core::U32> m_free;
};

} // namespace ekrixi::render::detail

#endif // EKRIXI_RENDER_RANGE_ALLOCATOR_HPP
