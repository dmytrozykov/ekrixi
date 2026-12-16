#ifndef EKRIXI_JOBS_CPU_BUDGET_HPP
#define EKRIXI_JOBS_CPU_BUDGET_HPP

#include <filesystem>
#include <optional>
#include <string_view>

namespace ekrixi::jobs
{

// The most workers a JobSystem starts, however they were asked for.
inline constexpr int kMaxWorkers = 64;

// What the OS says about the CPUs this process may use.
struct CpuInfo
{
    int logical = 1;  // logical CPUs of the machine, at least 1
    int affinity = 0; // CPUs in the affinity mask, 0 if unknown
    // CPUs allowed by a cgroup or job object.
    std::optional<double> quota = std::nullopt;
};

struct CpuBudget
{
    int usable = 1;   // CPUs the process can keep busy
    int reserved = 1; // of those, left for threads that are not workers
    int workers = 1;
};

[[nodiscard]] CpuInfo detectCpu();

// The CPUs allowed by the contents of a cgroup v2 cpu.max file ("quota
// period" in microseconds). nullopt when unlimited ("max") or malformed.
[[nodiscard]] std::optional<double> parseCgroupCpuMax(std::string_view text);

// The smallest CFS quota, in CPUs, of the cgroup v1 cpu group named in
// `selfCgroup` (the contents of /proc/self/cgroup) and those above it, read
// below `mount`. Groups missing there, as in a container, are skipped.
[[nodiscard]] std::optional<double>
cgroupV1Quota(const std::filesystem::path& mount, std::string_view selfCgroup);

// `workerOverride` above 0 asks for that many workers instead of the default.
[[nodiscard]] CpuBudget planWorkers(const CpuInfo& cpu, int workerOverride);

} // namespace ekrixi::jobs

#endif // EKRIXI_JOBS_CPU_BUDGET_HPP
