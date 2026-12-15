#ifndef EKRIXI_WORLD_CHUNK_HPP
#define EKRIXI_WORLD_CHUNK_HPP

#include <array>
#include <cstddef>

#include "core/core.hpp"
#include "world/block.hpp"

namespace ekrixi::world
{

// Blocks per chunk edge. One row of a chunk fits in a U32 bitmask, which the
// mesher relies on.
constexpr int kChunkSize = 32;
constexpr int kChunkVolume = kChunkSize * kChunkSize * kChunkSize;

// Position in chunk units; the chunk covers world blocks
// [pos * kChunkSize, (pos + 1) * kChunkSize).
struct ChunkPos
{
    core::I32 x = 0;
    core::I32 y = 0;
    core::I32 z = 0;

    [[nodiscard]] bool operator==(const ChunkPos&) const = default;
};

struct ChunkPosHash
{
    [[nodiscard]] std::size_t operator()(const ChunkPos& pos) const
    {
        // Large odd multipliers spread neighbouring chunks across buckets.
        constexpr std::size_t kPrimeX = 73856093U;
        constexpr std::size_t kPrimeY = 19349663U;
        constexpr std::size_t kPrimeZ = 83492791U;
        return (static_cast<std::size_t>(pos.x) * kPrimeX) ^
               (static_cast<std::size_t>(pos.y) * kPrimeY) ^
               (static_cast<std::size_t>(pos.z) * kPrimeZ);
    }
};

// A kChunkSize^3 cube of blocks. Coordinates are local, 0..kChunkSize-1, and
// are not bounds-checked beyond what std::array::at does.
class Chunk
{
public:
    explicit Chunk(ChunkPos position = {}) : m_position(position) {}

    [[nodiscard]] static constexpr bool inBounds(int x, int y, int z)
    {
        return x >= 0 && x < kChunkSize && y >= 0 && y < kChunkSize && z >= 0 &&
               z < kChunkSize;
    }

    [[nodiscard]] BlockId get(int x, int y, int z) const
    {
        return m_blocks.at(index(x, y, z));
    }

    // Marks the chunk dirty (needs remeshing) if the block changes.
    void set(int x, int y, int z, BlockId id);

    [[nodiscard]] bool isEmpty() const { return m_solidCount == 0; }

    [[nodiscard]] bool isFull() const { return m_solidCount == kChunkVolume; }

    [[nodiscard]] int solidCount() const { return m_solidCount; }

    [[nodiscard]] const ChunkPos& position() const { return m_position; }

    [[nodiscard]] bool isDirty() const { return m_dirty; }

    void clearDirty() { m_dirty = false; }

private:
    [[nodiscard]] static constexpr std::size_t index(int x, int y, int z)
    {
        return static_cast<std::size_t>(x) +
               (static_cast<std::size_t>(z) * kChunkSize) +
               (static_cast<std::size_t>(y) * kChunkSize * kChunkSize);
    }

    std::array<BlockId, kChunkVolume> m_blocks{};
    ChunkPos m_position;
    int m_solidCount = 0;
    bool m_dirty = true;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_CHUNK_HPP
