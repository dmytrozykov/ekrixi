#include "core/job_pool.hpp"

#include <algorithm>
#include <thread>
#include <utility>

#include <BS_thread_pool.hpp>

namespace ekrixi::core
{

struct JobPool::Threads
{
    BS::priority_thread_pool pool{
        std::max(std::thread::hardware_concurrency(), 2U) - 1U};
};

JobPool::JobPool() : m_threads(std::make_unique<Threads>()) {}

JobPool::~JobPool() = default;

void JobPool::run(std::function<void()> job, Priority priority)
{
    m_threads->pool.detach_task(std::move(job), priority == Priority::High
                                                    ? BS::pr::high
                                                    : BS::pr::normal);
}

int JobPool::workers() const
{
    return static_cast<int>(m_threads->pool.get_thread_count());
}

} // namespace ekrixi::core
