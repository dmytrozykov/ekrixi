#ifndef EKRIXI_JOBS_OUTBOX_HPP
#define EKRIXI_JOBS_OUTBOX_HPP

#include <atomic>
#include <cstddef>
#include <iterator>
#include <mutex>
#include <utility>
#include <vector>

namespace ekrixi::jobs
{

// Where jobs put their results for the thread that started them. Jobs may
// outlive that owner, so both sides hold it by shared_ptr.
template <typename T>
class Outbox
{
public:
    // Jobs that haven't started yet should not bother.
    void cancel() { m_cancelled = true; }

    [[nodiscard]] bool cancelled() const { return m_cancelled; }

    void push(T item)
    {
        const std::scoped_lock lock(m_mutex);
        m_items.push_back(std::move(item));
    }

    // Everything pushed since the last call, oldest first.
    [[nodiscard]] std::vector<T> take()
    {
        const std::scoped_lock lock(m_mutex);
        return std::exchange(m_items, {});
    }

    // Returns the items of `taken` from `first` on, ahead of newer ones.
    void putBack(std::vector<T>& taken, std::size_t first)
    {
        const std::scoped_lock lock(m_mutex);
        m_items.insert(m_items.begin(),
                       std::make_move_iterator(
                           taken.begin() + static_cast<std::ptrdiff_t>(first)),
                       std::make_move_iterator(taken.end()));
    }

private:
    std::mutex m_mutex;
    std::vector<T> m_items; // guarded by m_mutex
    std::atomic<bool> m_cancelled = false;
};

} // namespace ekrixi::jobs

#endif // EKRIXI_JOBS_OUTBOX_HPP
