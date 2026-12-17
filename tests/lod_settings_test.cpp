#include <array>

#include <catch2/catch_test_macros.hpp>

#include "settings/settings.hpp"

using namespace ekrixi;

namespace
{

constexpr std::array<DetailQuality, 4> kQualities = {
    DetailQuality::Low, DetailQuality::Medium, DetailQuality::High,
    DetailQuality::VeryHigh};

} // namespace

TEST_CASE("detail quality names survive saving and parsing", "[settings][lod]")
{
    for (const DetailQuality quality : kQualities)
    {
        CHECK(parseDetailQuality(detailQualityKey(quality)) == quality);
    }
    CHECK(parseDetailQuality("ultra") == DetailQuality::Medium);
}

TEST_CASE("setting a quality applies its preset", "[settings][lod]")
{
    Settings settings;
    CHECK(settings.lod == lodPreset(settings.lodQuality));
    CHECK(settings.vegetation == vegetationPreset(settings.vegetationQuality));

    settings.setLodQuality(DetailQuality::High);
    settings.setVegetationQuality(DetailQuality::Low);
    CHECK(settings.lod == lodPreset(DetailQuality::High));
    CHECK(settings.vegetation == vegetationPreset(DetailQuality::Low));
}

TEST_CASE("every detail preset is in order", "[settings][lod]")
{
    for (const DetailQuality quality : kQualities)
    {
        const world_renderer::LodSettings lod = lodPreset(quality);
        for (std::size_t i = 1; i < lod.levelEnd.size(); ++i)
        {
            CHECK(lod.levelEnd.at(i - 1) < lod.levelEnd.at(i));
        }
        CHECK(lod.treeSparseDistance <= lod.treeTextureDistance);
        CHECK(lod.treeTextureDistance <= lod.treeMediumDistance);
        CHECK(lod.treeMediumDistance <= lod.treeSimpleDistance);
        CHECK(lod.treeSimpleDistance <= lod.treeSpriteDistance);
        CHECK(lod.itemLowDistance <= lod.itemFadeStart);
        CHECK(lod.itemFadeStart <= lod.itemFadeEnd);
        const world_renderer::VegetationLodSettings grass =
            vegetationPreset(quality);
        CHECK(grass.lowDistance <= grass.fadeStart);
        CHECK(grass.fadeStart <= grass.fadeEnd);
    }
}

TEST_CASE("a higher quality never draws less", "[settings][lod]")
{
    for (std::size_t q = 1; q < kQualities.size(); ++q)
    {
        const world_renderer::LodSettings low = lodPreset(kQualities.at(q - 1));
        const world_renderer::LodSettings high = lodPreset(kQualities.at(q));
        for (std::size_t i = 0; i < low.levelEnd.size(); ++i)
        {
            CHECK(low.levelEnd.at(i) <= high.levelEnd.at(i));
        }
        CHECK(low.renderDistance <= high.renderDistance);
        CHECK(low.treeSparseDistance <= high.treeSparseDistance);
        CHECK(low.treeTextureDistance <= high.treeTextureDistance);
        CHECK(low.treeMediumDistance <= high.treeMediumDistance);
        CHECK(low.treeSimpleDistance <= high.treeSimpleDistance);
        CHECK(low.treeSpriteDistance <= high.treeSpriteDistance);
        CHECK(low.itemLowDistance <= high.itemLowDistance);
        CHECK(low.itemFadeStart <= high.itemFadeStart);
        CHECK(low.itemFadeEnd <= high.itemFadeEnd);
        const world_renderer::VegetationLodSettings lowGrass =
            vegetationPreset(kQualities.at(q - 1));
        const world_renderer::VegetationLodSettings highGrass =
            vegetationPreset(kQualities.at(q));
        CHECK(lowGrass.lowDistance <= highGrass.lowDistance);
        CHECK(lowGrass.fadeStart <= highGrass.fadeStart);
        CHECK(lowGrass.fadeEnd <= highGrass.fadeEnd);
    }
}

TEST_CASE("distance fog ends inside what each preset draws", "[settings][lod]")
{
    float lastEnd = 0.0F;
    for (const DetailQuality quality : kQualities)
    {
        const world_renderer::LodSettings lod = lodPreset(quality);
        const world_renderer::FogRange fog =
            world_renderer::fogRange(lod.renderDistance, lod);
        const auto drawn =
            static_cast<float>(lod.renderDistance * world::kChunkSize);
        CHECK(0.0F < fog.start);
        CHECK(fog.start < fog.end);
        CHECK(fog.end < drawn);
        CHECK(lastEnd < fog.end);
        lastEnd = fog.end;
    }
}

TEST_CASE("distance fog without terrain LOD ends inside the full-detail chunks",
          "[settings][lod]")
{
    world_renderer::LodSettings lod = lodPreset(DetailQuality::VeryHigh);
    lod.terrainLod = false;
    const world_renderer::FogRange fog =
        world_renderer::fogRange(lod.renderDistance, lod);
    CHECK(fog.end < static_cast<float>(Settings::kMaxFullDetailDistance *
                                       world::kChunkSize));
    CHECK(fog.start < fog.end);
}
