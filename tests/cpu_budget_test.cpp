#include <optional>

#include <catch2/catch_test_macros.hpp>

#include "jobs/cpu_budget.hpp"

using ekrixi::jobs::kMaxWorkers;
using ekrixi::jobs::parseCgroupCpuMax;
using ekrixi::jobs::planWorkers;

TEST_CASE("cpu.max gives the CPUs of a quota", "[jobs]")
{
    CHECK(parseCgroupCpuMax("200000 100000") == std::optional<double>(2.0));
    CHECK(parseCgroupCpuMax("150000 100000\n") == std::optional<double>(1.5));
    CHECK(parseCgroupCpuMax("50000 100000") == std::optional<double>(0.5));

    CHECK_FALSE(parseCgroupCpuMax("max 100000").has_value());
    CHECK_FALSE(parseCgroupCpuMax("-1 100000").has_value());
    CHECK_FALSE(parseCgroupCpuMax("100000 0").has_value());
    CHECK_FALSE(parseCgroupCpuMax("100000").has_value());
    CHECK_FALSE(parseCgroupCpuMax("100000abc 100000").has_value());
    CHECK_FALSE(parseCgroupCpuMax("").has_value());
}

TEST_CASE("workers are the usable CPUs less the reserved ones", "[jobs]")
{
    CHECK(planWorkers({.logical = 1}, 0).workers == 1);
    CHECK(planWorkers({.logical = 2}, 0).workers == 1);
    CHECK(planWorkers({.logical = 4}, 0).workers == 2);
    CHECK(planWorkers({.logical = 16}, 0).workers == 14);
}

TEST_CASE("an affinity mask or a quota limits the usable CPUs", "[jobs]")
{
    CHECK(planWorkers({.logical = 16, .affinity = 4}, 0).usable == 4);
    CHECK(planWorkers({.logical = 16, .quota = 2.0}, 0).usable == 2);
    CHECK(planWorkers({.logical = 16, .quota = 2.0}, 0).workers == 1);
    CHECK(planWorkers({.logical = 16, .quota = 1.5}, 0).usable == 2);
    CHECK(planWorkers({.logical = 16, .quota = 0.5}, 0).usable == 1);
    CHECK(planWorkers({.logical = 16, .affinity = 4, .quota = 8.0}, 0).usable ==
          4);
    CHECK(planWorkers({.logical = 8, .quota = 1e12}, 0).usable == 8);
}

TEST_CASE("an override replaces the default worker count", "[jobs]")
{
    CHECK(planWorkers({.logical = 4}, 7).workers == 7);
    CHECK(planWorkers({.logical = 4}, 1000).workers == kMaxWorkers);
    CHECK(planWorkers({.logical = 4}, -3).workers == 2);
}
