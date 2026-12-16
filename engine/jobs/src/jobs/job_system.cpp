#include "jobs/job_system.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <optional>

#include <tracy/Tracy.hpp>

namespace ekrixi::jobs
{

JobSystem::JobSystem(const JobSystemConfig& config)
    : m_budget(planWorkers(detectCpu(), config.workerThreads))
{
    m_threads.reserve(static_cast<std::size_t>(m_budget.workers));
    try
    {
        for (int i = 0; i < m_budget.workers; ++i)
        {
            m_threads.emplace_back([this, i] { work(i); });
        }
    }
    catch (...)
    {
        // The destructor will not run, and destroying a joinable thread
        // terminates the process.
        stop();
        throw;
    }
}

JobSystem::~JobSystem()
{
    stop();
}

void JobSystem::stop()
{
    {
        const std::scoped_lock lock(m_mutex);
        m_stopping = true;
    }
    m_wake.notify_all();
    for (std::thread& thread : m_threads)
    {
        thread.join();
    }
}

JobHandle JobSystem::run(std::string name, Workload workload,
                         std::function<void()> job)
{
    auto state = std::make_shared<std::atomic<JobHandle::State>>(
        JobHandle::State::Pending);
    {
        const std::scoped_lock lock(m_mutex);
        std::deque<Job>& queue =
            workload == Workload::Latency ? m_latency : m_throughput;
        queue.push_back(
            {.name = std::move(name), .body = std::move(job), .state = state});
    }
    m_wake.notify_one();
    return JobHandle(std::move(state));
}

void JobSystem::waitIdle()
{
    std::unique_lock lock(m_mutex);
    m_idle.wait(lock, [this] { return m_running == 0 && queuesEmpty(); });
}

std::vector<JobFailure> JobSystem::takeFailures()
{
    const std::scoped_lock lock(m_mutex);
    return std::exchange(m_failures, {});
}

std::uint64_t JobSystem::failedTotal() const
{
    const std::scoped_lock lock(m_mutex);
    return m_failedTotal;
}

bool JobSystem::runnable() const
{
    const int throughputLimit = std::max(m_budget.workers - 1, 1);
    return !m_latency.empty() ||
           (!m_throughput.empty() && m_runningThroughput < throughputLimit);
}

bool JobSystem::queuesEmpty() const
{
    return m_latency.empty() && m_throughput.empty();
}

void JobSystem::work([[maybe_unused]] int index)
{
#ifdef TRACY_ENABLE
    tracy::SetThreadName(("Worker " + std::to_string(index)).c_str());
#endif
    std::unique_lock lock(m_mutex);
    while (true)
    {
        m_wake.wait(lock, [this]
                    { return runnable() || (m_stopping && queuesEmpty()); });
        if (!runnable())
        {
            // Workers held back by the throughput limit have to see that the
            // queues are empty now.
            m_wake.notify_all();
            return;
        }

        const bool throughput = m_latency.empty();
        std::deque<Job>& queue = throughput ? m_throughput : m_latency;
        Job job = std::move(queue.front());
        queue.pop_front();
        ++m_running;
        m_runningThroughput += throughput ? 1 : 0;
        lock.unlock();

        std::optional<std::string> error;
        try
        {
            ZoneScopedN("job");
            ZoneText(job.name.data(), job.name.size());
            job.body();
        }
        catch (const std::exception& e)
        {
            error = e.what();
        }
        catch (...)
        {
            error = "unknown exception";
        }
        // Releases what the job captured before it counts as finished.
        job.body = nullptr;

        lock.lock();
        if (error)
        {
            m_failures.push_back(
                {.job = std::move(job.name), .error = std::move(*error)});
            ++m_failedTotal;
        }
        job.state->store(error ? JobHandle::State::Failed
                               : JobHandle::State::Done,
                         std::memory_order_release);
        --m_running;
        if (throughput)
        {
            --m_runningThroughput;
            // This worker may take a Latency job next, leaving the slot it
            // freed to a sleeping one.
            if (!m_throughput.empty())
            {
                m_wake.notify_one();
            }
        }
        if (m_running == 0 && queuesEmpty())
        {
            m_idle.notify_all();
        }
    }
}

} // namespace ekrixi::jobs
