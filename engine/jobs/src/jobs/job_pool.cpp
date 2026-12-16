#include "jobs/job_pool.hpp"

#include <algorithm>
#include <thread>
#include <utility>

#include <BS_thread_pool.hpp>

namespace ekrixi::jobs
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
    // BS::thread_pool swallows what a task throws; noexcept terminates instead,
    // as a lost job would leave its owner waiting for it forever.
    m_threads->pool.detach_task([job = std::move(job)]() noexcept { job(); },
                                priority == Priority::High ? BS::pr::high
                                                           : BS::pr::normal);
}

int JobPool::workers() const
{
    return static_cast<int>(m_threads->pool.get_thread_count());
}

} // namespace ekrixi::jobs
