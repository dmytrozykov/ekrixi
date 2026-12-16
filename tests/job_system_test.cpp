#include <atomic>
#include <chrono>
#include <future>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "jobs/job_system.hpp"

using ekrixi::jobs::JobHandle;
using ekrixi::jobs::JobSystem;
using ekrixi::jobs::Workload;

namespace
{

// Long enough that only a job that will never run misses it.
constexpr auto kPatience = std::chrono::seconds(10);

// Holds jobs until opened. It opens itself when destroyed, so a failed test
// does not leave a JobSystem waiting for its jobs.
class Gate
{
public:
    Gate() = default;

    ~Gate() { open(); }

    Gate(const Gate&) = delete;
    Gate& operator=(const Gate&) = delete;
    Gate(Gate&&) = delete;
    Gate& operator=(Gate&&) = delete;

    void open()
    {
        if (!m_opened)
        {
            m_opened = true;
            m_promise.set_value();
        }
    }

    void wait() const { m_future.wait(); }

private:
    std::promise<void> m_promise;
    std::shared_future<void> m_future = m_promise.get_future().share();
    bool m_opened = false;
};

} // namespace

TEST_CASE("every job runs, and waitIdle waits for all of them", "[jobs]")
{
    std::atomic<int> ran = 0;
    JobSystem jobs({.workerThreads = 4});
    std::vector<JobHandle> handles;
    handles.reserve(1000);
    for (int i = 0; i < 1000; ++i)
    {
        handles.push_back(jobs.run(
            "count", i % 2 == 0 ? Workload::Latency : Workload::Throughput,
            [&ran] { ++ran; }));
    }
    jobs.waitIdle();

    CHECK(ran == 1000);
    for (const JobHandle& handle : handles)
    {
        CHECK(handle.state() == JobHandle::State::Done);
    }
    CHECK(jobs.failedTotal() == 0);
}

TEST_CASE("destroying a job system runs what is still queued", "[jobs]")
{
    std::atomic<int> ran = 0;
    for (int round = 0; round < 50; ++round)
    {
        JobSystem jobs({.workerThreads = 3});
        for (int i = 0; i < 20; ++i)
        {
            jobs.run("count", Workload::Throughput, [&ran] { ++ran; });
        }
    }
    CHECK(ran == 1000);
}

TEST_CASE("a job that throws is reported and not fatal", "[jobs]")
{
    JobSystem jobs({.workerThreads = 1});
    const JobHandle named = jobs.run("first", Workload::Latency, []
                                     { throw std::runtime_error("broken"); });
    const JobHandle other =
        jobs.run("second", Workload::Latency, [] { throw 42; });
    const JobHandle fine = jobs.run("third", Workload::Latency, [] {});
    jobs.waitIdle();

    CHECK(named.state() == JobHandle::State::Failed);
    CHECK(other.state() == JobHandle::State::Failed);
    CHECK(fine.state() == JobHandle::State::Done);

    const auto failures = jobs.takeFailures();
    REQUIRE(failures.size() == 2);
    CHECK(failures.at(0).job == "first");
    CHECK(failures.at(0).error == "broken");
    CHECK(failures.at(1).job == "second");
    CHECK(failures.at(1).error == "unknown exception");
    CHECK(jobs.takeFailures().empty());
    CHECK(jobs.failedTotal() == 2);
}

TEST_CASE("latency jobs go first, each workload in order", "[jobs]")
{
    std::vector<int> order; // only the single worker writes it
    Gate gate;
    JobSystem jobs({.workerThreads = 1});
    std::promise<void> started;
    jobs.run("block", Workload::Latency,
             [&]
             {
                 started.set_value();
                 gate.wait();
             });
    REQUIRE(started.get_future().wait_for(kPatience) ==
            std::future_status::ready);

    jobs.run("t1", Workload::Throughput, [&] { order.push_back(3); });
    jobs.run("l1", Workload::Latency, [&] { order.push_back(1); });
    jobs.run("t2", Workload::Throughput, [&] { order.push_back(4); });
    jobs.run("l2", Workload::Latency, [&] { order.push_back(2); });
    gate.open();
    jobs.waitIdle();

    CHECK(order == std::vector<int>{1, 2, 3, 4});
}

TEST_CASE("throughput jobs leave a worker for latency ones", "[jobs]")
{
    Gate gate;
    std::atomic<int> started = 0;
    JobSystem jobs({.workerThreads = 2});
    const auto hold = [&]
    {
        ++started;
        gate.wait();
    };
    const JobHandle first = jobs.run("one", Workload::Throughput, hold);
    const JobHandle second = jobs.run("two", Workload::Throughput, hold);

    std::promise<void> ran;
    jobs.run("quick", Workload::Latency, [&ran] { ran.set_value(); });
    REQUIRE(ran.get_future().wait_for(kPatience) == std::future_status::ready);

    CHECK(started <= 1);
    CHECK_FALSE(second.finished());

    gate.open();
    jobs.waitIdle();
    CHECK(started == 2);
    CHECK(first.finished());
    CHECK(second.finished());
}
