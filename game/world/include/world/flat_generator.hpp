#ifndef EKRIXI_WORLD_FLAT_GENERATOR_HPP
#define EKRIXI_WORLD_FLAT_GENERATOR_HPP

#include <memory>
#include <vector>

#include "content/block_registry.hpp"
#include "world/world_generator.hpp"

namespace ekrixi::world
{

using namespace ekrixi::content;

// One band of a flat world.
struct FlatLayer
{
    BlockId block = kAir;
    int thickness = 0; // blocks
};

// A perfectly flat world: layers stacked upward from block y = 0 (first layer
// at the bottom), air above, and the first layer repeated below y = 0.
class FlatGenerator final : public WorldGenerator
{
public:
    explicit FlatGenerator(const std::vector<FlatLayer>& layers);

    void generate(Chunk& chunk) const override;

private:
    [[nodiscard]] BlockId blockAt(core::I32 y) const;

    std::vector<BlockId> m_column; // block for each y in [0, size)
    BlockId m_below = kAir;        // y < 0
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_FLAT_GENERATOR_HPP
