#ifndef EKRIXI_JOBS_JOB_POOL_HPP
#define EKRIXI_JOBS_JOB_POOL_HPP

#include <cstdint>
#include <functional>
#include <memory>

namespace ekrixi::jobs
{

// Worker threads shared by everything that works in the background, one fewer
// than the cores so one is left for the game itself. Jobs must not throw: an
// exception escaping one terminates the process.
class JobPool
{
public:
    // Queued High jobs start before queued Normal ones.
    enum class Priority : std::uint8_t
    {
        Normal,
        High,
    };

    JobPool();
    // Waits for every job, queued ones included.
    ~JobPool();

    JobPool(const JobPool&) = delete;
    JobPool& operator=(const JobPool&) = delete;
    JobPool(JobPool&&) = delete;
    JobPool& operator=(JobPool&&) = delete;

    void run(std::function<void()> job, Priority priority);

    [[nodiscard]] int workers() const;

private:
    struct Threads;
    std::unique_ptr<Threads> m_threads;
};

} // namespace ekrixi::jobs

#endif // EKRIXI_JOBS_JOB_POOL_HPP
