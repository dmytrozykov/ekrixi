#ifndef EKRIXI_JOBS_JOB_SYSTEM_HPP
#define EKRIXI_JOBS_JOB_SYSTEM_HPP

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "jobs/cpu_budget.hpp"

namespace ekrixi::jobs
{

enum class Workload : std::uint8_t
{
    // Short jobs a frame is waiting for. Queued ones start first.
    Latency,
    // Long jobs, where only the total rate matters. They never take the last
    // worker (unless there is only one), so Latency jobs do not wait for them.
    Throughput,
};

struct JobSystemConfig
{
    int workerThreads = 0; // 0 picks a number for this machine
};

// A job that threw.
struct JobFailure
{
    std::string job;
    std::string error;
};

// What became of one job. Copies share the state.
class JobHandle
{
public:
    enum class State : std::uint8_t
    {
        Pending, // queued or running
        Done,
        Failed,
    };

    [[nodiscard]] State state() const
    {
        return m_state->load(std::memory_order_acquire);
    }

    [[nodiscard]] bool finished() const { return state() != State::Pending; }

private:
    friend class JobSystem;

    explicit JobHandle(std::shared_ptr<std::atomic<State>> state)
        : m_state(std::move(state))
    {
    }

    std::shared_ptr<std::atomic<State>> m_state;
};

// Worker threads shared by everything that works in the background. A job that
// throws is recorded as a JobFailure and its handle reads Failed; it is not run
// again. Its owner is responsible for noticing.
class JobSystem
{
public:
    explicit JobSystem(const JobSystemConfig& config = {});
    // Waits for every job, queued ones included.
    ~JobSystem();

    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;
    JobSystem(JobSystem&&) = delete;
    JobSystem& operator=(JobSystem&&) = delete;

    // Jobs of one workload start in the order they were given. `name` is for
    // failure reports.
    JobHandle run(std::string name, Workload workload,
                  std::function<void()> job);

    // Blocks until nothing is queued or running. Not to be called from a job.
    void waitIdle();

    [[nodiscard]] int workers() const { return m_budget.workers; }

    [[nodiscard]] const CpuBudget& budget() const { return m_budget; }

    // The jobs that failed since the last call, oldest first.
    [[nodiscard]] std::vector<JobFailure> takeFailures();

    [[nodiscard]] std::uint64_t failedTotal() const;

private:
    struct Job
    {
        std::string name;
        std::function<void()> body;
        std::shared_ptr<std::atomic<JobHandle::State>> state;
    };

    void work(int index);
    // Lets the workers empty the queues, then joins them.
    void stop();
    // Whether a worker may take a job now. Needs m_mutex.
    [[nodiscard]] bool runnable() const;
    // Needs m_mutex.
    [[nodiscard]] bool queuesEmpty() const;

    const CpuBudget m_budget;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake; // for workers
    std::condition_variable m_idle; // for waitIdle()
    // The rest is guarded by m_mutex, m_threads aside.
    std::deque<Job> m_latency;
    std::deque<Job> m_throughput;
    std::vector<JobFailure> m_failures;
    std::uint64_t m_failedTotal = 0;
    int m_running = 0;
    int m_runningThroughput = 0;
    bool m_stopping = false;
    std::vector<std::thread> m_threads;
};

} // namespace ekrixi::jobs

#endif // EKRIXI_JOBS_JOB_SYSTEM_HPP
