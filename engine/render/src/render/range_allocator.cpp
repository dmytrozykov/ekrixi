#include "render/range_allocator.hpp"

#include <iterator>

namespace ekrixi::render::detail
{

using core::U32;

RangeAllocator::RangeAllocator(U32 capacity) : m_capacity(capacity)
{
    if (capacity > 0)
    {
        m_free.emplace(0, capacity);
    }
}

U32 RangeAllocator::allocate(U32 count)
{
    if (count == 0)
    {
        return kFailed;
    }

    auto best = m_free.end();
    for (auto it = m_free.begin(); it != m_free.end(); ++it)
    {
        if (it->second >= count &&
            (best == m_free.end() || it->second < best->second))
        {
            best = it;
            if (it->second == count)
            {
                break;
            }
        }
    }
    if (best == m_free.end())
    {
        return kFailed;
    }

    const U32 offset = best->first;
    const U32 left = best->second - count;
    m_free.erase(best);
    if (left > 0)
    {
        m_free.emplace(offset + count, left);
    }
    return offset;
}

void RangeAllocator::free(U32 offset, U32 count)
{
    if (count == 0)
    {
        return;
    }

    auto next = m_free.lower_bound(offset);
    U32 start = offset;
    U32 length = count;

    if (next != m_free.begin())
    {
        const auto prev = std::prev(next);
        if (prev->first + prev->second == offset)
        {
            start = prev->first;
            length += prev->second;
            m_free.erase(prev);
        }
    }
    if (next != m_free.end() && offset + count == next->first)
    {
        length += next->second;
        m_free.erase(next);
    }
    m_free.emplace(start, length);
}

bool RangeAllocator::unused() const
{
    return m_capacity == 0 ||
           (m_free.size() == 1 && m_free.begin()->second == m_capacity);
}

} // namespace ekrixi::render::detail
