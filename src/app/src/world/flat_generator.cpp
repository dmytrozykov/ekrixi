#include "world/flat_generator.hpp"

#include <algorithm>

namespace ekrixi::world
{

FlatGenerator::FlatGenerator(const std::vector<FlatLayer>& layers)
    : m_below(layers.empty() ? kAir : layers.front().block)
{
    for (const FlatLayer& layer : layers)
    {
        m_column.insert(m_column.end(),
                        static_cast<std::size_t>(std::max(layer.thickness, 0)),
                        layer.block);
    }
}

std::unique_ptr<FlatGenerator>
FlatGenerator::standard(const BlockRegistry& registry)
{
    return std::make_unique<FlatGenerator>(std::vector<FlatLayer>{
        {.block = registry.find("stone"), .thickness = 60},
        {.block = registry.find("dirt"), .thickness = 3},
        {.block = registry.find("grass"), .thickness = 1}});
}

BlockId FlatGenerator::blockAt(core::I32 y) const
{
    if (y < 0)
    {
        return m_below;
    }
    return static_cast<std::size_t>(y) < m_column.size()
               ? m_column.at(static_cast<std::size_t>(y))
               : kAir;
}

void FlatGenerator::generate(Chunk& chunk) const
{
    const core::I32 baseY = chunk.position().y * kChunkSize;

    // Most chunks lie wholly inside one layer (or in the air): keep those
    // uniform.
    const BlockId first = blockAt(baseY);
    bool uniform = true;
    for (int y = 1; y < kChunkSize && uniform; ++y)
    {
        uniform = blockAt(baseY + y) == first;
    }
    if (uniform)
    {
        chunk.fill(first);
        return;
    }

    for (int y = 0; y < kChunkSize; ++y)
    {
        const BlockId block = blockAt(baseY + y);
        if (block == kAir)
        {
            continue;
        }
        for (int z = 0; z < kChunkSize; ++z)
        {
            for (int x = 0; x < kChunkSize; ++x)
            {
                chunk.set(x, y, z, block);
            }
        }
    }
}

} // namespace ekrixi::world
