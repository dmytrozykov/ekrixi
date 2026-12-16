#include <algorithm>
#include <cmath>
#include <span>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "world/tree_crown.hpp"
#include "world_renderer/crown_packing.hpp"

using namespace ekrixi::world;
using namespace ekrixi::world_renderer;
using ekrixi::core::F32;
using ekrixi::core::U32;
using ekrixi::core::U64;
using Point = std::array<F32, 3>;

namespace
{

constexpr Point kBase = {10.5F, 4.0F, 12.5F};
constexpr int kHeight = 6;

F32 distance(const Point& a, const Point& b)
{
    return std::hypot(a.at(0) - b.at(0), a.at(1) - b.at(1), a.at(2) - b.at(2));
}

// How far `p` is from the segment a-b.
F32 distanceToSegment(const Point& p, const Point& a, const Point& b)
{
    const std::array<F32, 3> ab = {b.at(0) - a.at(0), b.at(1) - a.at(1),
                                   b.at(2) - a.at(2)};
    const F32 lengthSq =
        (ab.at(0) * ab.at(0)) + (ab.at(1) * ab.at(1)) + (ab.at(2) * ab.at(2));
    const F32 t = lengthSq > 0.0F
                      ? std::clamp(((p.at(0) - a.at(0)) * ab.at(0) +
                                    (p.at(1) - a.at(1)) * ab.at(1) +
                                    (p.at(2) - a.at(2)) * ab.at(2)) /
                                       lengthSq,
                                   0.0F, 1.0F)
                      : 0.0F;
    return distance(p, {a.at(0) + (t * ab.at(0)), a.at(1) + (t * ab.at(1)),
                        a.at(2) + (t * ab.at(2))});
}

bool sameCrown(const TreeCrown& a, const TreeCrown& b)
{
    std::vector<U32> branchesA;
    std::vector<U32> blobsA;
    std::vector<U32> branchesB;
    std::vector<U32> blobsB;
    packCrown(a, 1, 2, branchesA, blobsA);
    packCrown(b, 1, 2, branchesB, blobsB);
    return branchesA == branchesB && blobsA == blobsB;
}

} // namespace

TEST_CASE("a crown is a function of its seed", "[crown]")
{
    const TreeCrownParams params;
    const TreeCrown first = growCrown(42, kBase, kHeight, params);
    CHECK(sameCrown(first, growCrown(42, kBase, kHeight, params)));
    CHECK_FALSE(sameCrown(first, growCrown(43, kBase, kHeight, params)));
}

TEST_CASE("a crown has branches, with leaves at their ends", "[crown]")
{
    const TreeCrownParams params;
    for (U64 seed = 1; seed <= 50; ++seed)
    {
        const TreeCrown crown = growCrown(seed, kBase, kHeight, params);
        CHECK(crown.branches.size() >=
              static_cast<std::size_t>(params.minBranches));
        CHECK_FALSE(crown.blobs.empty());

        // Every branch end that no other branch starts from is a tip: it has
        // a leaf blob next to it, unless a nearby blob already covered it.
        for (const BranchSegment& branch : crown.branches)
        {
            const bool continues = std::ranges::any_of(
                crown.branches, [&](const BranchSegment& other)
                { return distance(other.start, branch.end) < 1e-4F; });
            if (continues)
            {
                continue;
            }
            const bool covered = std::ranges::any_of(
                crown.blobs, [&](const LeafBlob& blob)
                { return distance(blob.centre, branch.end) <= blob.radius; });
            CHECK(covered);
        }
    }
}

TEST_CASE("level 1 branches start on the trunk, in its upper part", "[crown]")
{
    const TreeCrownParams params;
    const F32 low =
        kBase.at(1) + (static_cast<F32>(params.branchStart) * kHeight) - 0.01F;
    const F32 high = kBase.at(1) + static_cast<F32>(kHeight);
    for (U64 seed = 1; seed <= 50; ++seed)
    {
        const TreeCrown crown = growCrown(seed, kBase, kHeight, params);
        int onTrunk = 0;
        for (const BranchSegment& branch : crown.branches)
        {
            if (std::abs(branch.start.at(0) - kBase.at(0)) < 1e-4F &&
                std::abs(branch.start.at(2) - kBase.at(2)) < 1e-4F)
            {
                ++onTrunk;
                CHECK(branch.start.at(1) >= low);
                CHECK(branch.start.at(1) <= high);
            }
        }
        CHECK(onTrunk >= params.minBranches);
        CHECK(onTrunk <= params.maxBranches);
    }
}

TEST_CASE("branches that leave a branch start on it", "[crown]")
{
    const TreeCrownParams params;
    int twigs = 0;
    for (U64 seed = 1; seed <= 50; ++seed)
    {
        const TreeCrown crown = growCrown(seed, kBase, kHeight, params);
        for (const BranchSegment& branch : crown.branches)
        {
            const bool onTrunk =
                std::abs(branch.start.at(0) - kBase.at(0)) < 1e-4F &&
                std::abs(branch.start.at(2) - kBase.at(2)) < 1e-4F;
            const bool joint = std::ranges::any_of(
                crown.branches, [&](const BranchSegment& other)
                { return distance(other.end, branch.start) < 1e-4F; });
            if (onTrunk || joint)
            {
                continue;
            }
            ++twigs;
            const bool onParent = std::ranges::any_of(
                crown.branches,
                [&](const BranchSegment& other)
                {
                    return &other != &branch &&
                           distanceToSegment(branch.start, other.start,
                                             other.end) < 1e-3F;
                });
            CHECK(onParent);
        }
    }
    CHECK(twigs > 0);
}

TEST_CASE("branches taper and thin out away from the trunk", "[crown]")
{
    const TreeCrown crown = growCrown(7, kBase, kHeight, {});
    for (const BranchSegment& branch : crown.branches)
    {
        CHECK(branch.endRadius <= branch.startRadius);
        CHECK(branch.endRadius > 0.0F);
        CHECK(branch.startRadius < 0.5F); // thinner than the trunk
    }
}

TEST_CASE("a crown stays within its reach", "[crown]")
{
    TreeCrownParams params;
    params.branchLength = 5.0; // far more than the reach allows
    params.blobRadius = 3.0;
    for (U64 seed = 1; seed <= 50; ++seed)
    {
        const TreeCrown crown = growCrown(seed, kBase, kHeight, params);
        const auto inside = [](const Point& p)
        {
            return std::abs(p.at(0) - kBase.at(0)) <= kCrownReachSide &&
                   std::abs(p.at(2) - kBase.at(2)) <= kCrownReachSide &&
                   p.at(1) >= kBase.at(1) &&
                   p.at(1) <= kBase.at(1) + kHeight + kCrownReachUp;
        };
        for (const BranchSegment& branch : crown.branches)
        {
            CHECK(inside(branch.start));
            CHECK(inside(branch.end));
        }
        for (const LeafBlob& blob : crown.blobs)
        {
            CHECK(inside(blob.centre));
        }
    }
}

TEST_CASE("no two blobs sit on top of each other", "[crown]")
{
    for (U64 seed = 1; seed <= 50; ++seed)
    {
        const TreeCrown crown = growCrown(seed, kBase, kHeight, {});
        for (std::size_t a = 0; a < crown.blobs.size(); ++a)
        {
            for (std::size_t b = a + 1; b < crown.blobs.size(); ++b)
            {
                CHECK(distance(crown.blobs.at(a).centre,
                               crown.blobs.at(b).centre) >=
                      0.6F * crown.blobs.at(a).radius);
            }
        }
    }
}

TEST_CASE("packed points come back to within 1/16 of a block", "[crown]")
{
    for (const Point& p : {Point{0.0F, 0.0F, 0.0F}, Point{31.5F, 7.3F, -4.2F},
                           Point{-15.9F, 40.0F, 46.0F}})
    {
        const Point q = unpackCrownPoint(packCrownPoint(p));
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            CHECK(std::abs(q.at(axis) - p.at(axis)) <= (1.0F / 32.0F) + 1e-5F);
        }
    }
}

TEST_CASE("packed records decode to the crown", "[crown]")
{
    const TreeCrown crown = growCrown(9, kBase, kHeight, {});
    std::vector<U32> branchWords;
    std::vector<U32> blobWords;
    packCrown(crown, 5, 6, branchWords, blobWords);

    REQUIRE(branchWords.size() == crown.branches.size() * kBranchWords);
    REQUIRE(blobWords.size() == crown.blobs.size() * kBlobWords);
    for (std::size_t i = 0; i < crown.branches.size(); ++i)
    {
        const BranchSegment& branch = crown.branches.at(i);
        const auto record =
            std::span(branchWords).subspan(i * kBranchWords, kBranchWords);
        CHECK(distance(unpackCrownPoint(record[0]), branch.start) < 0.1F);
        CHECK(distance(unpackCrownPoint(record[1]), branch.end) < 0.1F);
        CHECK(static_cast<F32>(record[2] & 255U) / 256.0F ==
              Catch::Approx(branch.startRadius).margin(1.0 / 256.0));
        CHECK((record[2] >> 16U) == 5U);
        CHECK(record[3] == branch.twist);
    }
    for (std::size_t i = 0; i < crown.blobs.size(); ++i)
    {
        const LeafBlob& blob = crown.blobs.at(i);
        const auto record =
            std::span(blobWords).subspan(i * kBlobWords, kBlobWords);
        CHECK(distance(unpackCrownPoint(record[0]), blob.centre) < 0.1F);
        CHECK(static_cast<F32>(record[1] & 255U) / 32.0F ==
              Catch::Approx(blob.radius).margin(1.0 / 32.0));
        CHECK((record[1] >> 16U) == blob.seed);
        CHECK((record[2] & 0xFFFFU) == 6U);
    }
}
