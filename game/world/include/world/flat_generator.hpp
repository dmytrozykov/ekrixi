#ifndef EKRIXI_WORLD_FLAT_GENERATOR_HPP
#define EKRIXI_WORLD_FLAT_GENERATOR_HPP

#include <memory>
#include <vector>

#include "content/block_registry.hpp"
#include "world/world_generator.hpp"

namespace ekrixi::world
{

// One band of a flat world.
struct FlatLayer
{
    content::BlockId block = content::kAir;
    int thickness = 0; // blocks
};

// A perfectly flat world: layers stacked upward from block y = 0 (first layer
// at the bottom), air above, and the first layer repeated below y = 0.
class FlatGenerator final : public WorldGenerator
{
public:
    explicit FlatGenerator(const std::vector<FlatLayer>& layers);

    void generate(Chunk& chunk) const override;
    [[nodiscard]] LodTileData
    generateLod(const LodTilePos& position,
                const content::BlockRegistry& registry) const override;

private:
    [[nodiscard]] content::BlockId blockAt(core::I32 y) const;

    std::vector<content::BlockId> m_column;   // block for each y in [0, size)
    content::BlockId m_below = content::kAir; // y < 0
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_FLAT_GENERATOR_HPP
