#include "jobs/cpu_budget.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#ifdef __linux__
#include <iterator>

#include <sched.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <bit>

#include <windows.h>
#endif

namespace ekrixi::jobs
{

namespace
{

// The main thread, which runs the game and submits to the GPU.
constexpr int kMainThreads = 1;
// The GPU driver's and the audio device's threads. Both mostly wait, so they
// share one CPU, and only where there are enough to spare.
constexpr int kDriverAndAudioThreads = 1;
constexpr int kCpusToSpareForThem = 4;

std::string firstLine(const std::filesystem::path& path)
{
    std::ifstream file(path);
    std::string line;
    std::getline(file, line);
    return line;
}

// The smallest limit `read` finds in `group` below `root` and those above it.
std::optional<double>
smallestQuota(const std::filesystem::path& root, std::filesystem::path group,
              std::optional<double> (*read)(const std::filesystem::path&))
{
    std::optional<double> smallest;
    while (true)
    {
        const std::optional<double> quota = read(root / group);
        if (quota && (!smallest || *quota < *smallest))
        {
            smallest = quota;
        }
        if (group.empty())
        {
            return smallest;
        }
        group = group.parent_path();
    }
}

#ifdef __linux__

// The smallest cpu.max limit of this process's cgroup and those above it.
std::optional<double> cgroupV2Quota()
{
    std::ifstream self("/proc/self/cgroup");
    std::filesystem::path group;
    bool found = false;
    for (std::string line; std::getline(self, line);)
    {
        if (line.starts_with("0::"))
        {
            group = std::filesystem::path(line.substr(3)).relative_path();
            found = true;
        }
    }
    if (!found)
    {
        return std::nullopt;
    }

    return smallestQuota(
        "/sys/fs/cgroup", group, [](const std::filesystem::path& directory)
        { return parseCgroupCpuMax(firstLine(directory / "cpu.max")); });
}

void detectLimits(CpuInfo& info)
{
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof(set), &set) == 0)
    {
        info.affinity = CPU_COUNT(&set);
    }
    info.quota = cgroupV2Quota();
    if (!info.quota)
    {
        std::ifstream self("/proc/self/cgroup");
        const std::string groups{std::istreambuf_iterator<char>(self), {}};
        info.quota = cgroupV1Quota("/sys/fs/cgroup/cpu", groups);
    }
}

#elif defined(_WIN32)

void detectLimits(CpuInfo& info)
{
    const DWORD all = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    info.logical = std::max(static_cast<int>(all), 1);

    DWORD_PTR process = 0;
    DWORD_PTR system = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &process, &system) != 0 &&
        process != system)
    {
        info.affinity = std::popcount(process);
    }

    // A null job is the one this process belongs to, if any.
    JOBOBJECT_CPU_RATE_CONTROL_INFORMATION rate{};
    constexpr DWORD kHardCap = JOB_OBJECT_CPU_RATE_CONTROL_ENABLE |
                               JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
    if (QueryInformationJobObject(nullptr, JobObjectCpuRateControlInformation,
                                  &rate, sizeof(rate), nullptr) != 0 &&
        (rate.ControlFlags & kHardCap) == kHardCap)
    {
        // CpuRate is in hundredths of a percent of all processors.
        info.quota = static_cast<double>(rate.CpuRate) / 10000.0 *
                     static_cast<double>(info.logical);
    }
}

#else

// macOS has neither affinity masks nor CPU quotas to ask about.
void detectLimits(CpuInfo& /*info*/) {}

#endif

} // namespace

CpuInfo detectCpu()
{
    CpuInfo info;
    info.logical =
        static_cast<int>(std::max(std::thread::hardware_concurrency(), 1U));
    detectLimits(info);
    return info;
}

std::optional<double> parseCgroupCpuMax(std::string_view text)
{
    std::istringstream stream{std::string(text)};
    long long quota = 0;
    long long period = 0;
    if (!(stream >> quota >> period) || quota <= 0 || period <= 0)
    {
        return std::nullopt;
    }
    return static_cast<double>(quota) / static_cast<double>(period);
}

std::optional<double> cgroupV1Quota(const std::filesystem::path& mount,
                                    std::string_view selfCgroup)
{
    // Lines are "id:controller,controller:path".
    std::filesystem::path group;
    std::istringstream lines{std::string(selfCgroup)};
    for (std::string line; std::getline(lines, line);)
    {
        const std::size_t first = line.find(':');
        const std::size_t second = line.find(':', first + 1);
        if (first == std::string::npos || second == std::string::npos)
        {
            continue;
        }
        const std::string controllers =
            "," + line.substr(first + 1, second - first - 1) + ",";
        if (controllers.find(",cpu,") != std::string::npos)
        {
            group =
                std::filesystem::path(line.substr(second + 1)).relative_path();
        }
    }

    return smallestQuota(mount, group,
                         [](const std::filesystem::path& directory)
                         {
                             // A quota of -1 means unlimited, which the parser
                             // rejects.
                             return parseCgroupCpuMax(
                                 firstLine(directory / "cpu.cfs_quota_us") +
                                 " " +
                                 firstLine(directory / "cpu.cfs_period_us"));
                         });
}

CpuBudget planWorkers(const CpuInfo& cpu, int workerOverride)
{
    int usable = std::max(cpu.logical, 1);
    if (cpu.affinity > 0)
    {
        usable = std::min(usable, cpu.affinity);
    }
    // Compared as doubles, so a huge quota cannot overflow the conversion.
    if (cpu.quota && *cpu.quota < static_cast<double>(usable))
    {
        usable = std::max(static_cast<int>(std::ceil(*cpu.quota)), 1);
    }

    const int reserved =
        kMainThreads +
        (usable >= kCpusToSpareForThem ? kDriverAndAudioThreads : 0);
    const int workers =
        workerOverride > 0 ? workerOverride : std::max(usable - reserved, 1);
    return {.usable = usable,
            .reserved = reserved,
            .workers = std::min(workers, kMaxWorkers)};
}

} // namespace ekrixi::jobs
