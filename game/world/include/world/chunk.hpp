#ifndef EKRIXI_WORLD_CHUNK_HPP
#define EKRIXI_WORLD_CHUNK_HPP

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>

#include "content/block.hpp"
#include "core/core.hpp"

namespace ekrixi::world
{

// Blocks per chunk edge. One row of a chunk fits in a U32 bitmask, which the
// mesher relies on.
constexpr int kChunkSize = 32;
constexpr int kChunkVolume = kChunkSize * kChunkSize * kChunkSize;

// log2(kChunkSize), for converting world block coordinates to chunk ones.
constexpr int kChunkShift = 5;
static_assert((1 << kChunkShift) == kChunkSize,
              "kChunkShift must be log2(kChunkSize)");

// Chunk that contains world block coordinate `block` (along one axis). Floors,
// so negative coordinates land in negative chunks.
[[nodiscard]] constexpr core::I32 chunkCoord(core::I32 block)
{
    return block >> kChunkShift;
}

// Position of world block coordinate `block` inside its chunk, 0..kChunkSize-1.
[[nodiscard]] constexpr int localCoord(core::I32 block)
{
    return static_cast<int>(block & (kChunkSize - 1));
}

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
//
// A chunk made of one block type (all air, all stone...) stores just that id;
// the 64 KB block array is allocated by the first set() that changes a block.
//
// Copies share the block array and the first write to either one copies it
// (copy on write, decided by the array's use count), so a copy never sees later
// edits. snapshot() makes a copy for another thread to read, so the owner can
// keep editing while the snapshot is read. Only the thread that owns a chunk
// may write to it or snapshot it; a snapshot may be read, and dropped, on any
// other thread, and must not be written to.
class Chunk
{
public:
    explicit Chunk(ChunkPos position = {}) : m_position(position) {}

    [[nodiscard]] static constexpr bool inBounds(int x, int y, int z)
    {
        return x >= 0 && x < kChunkSize && y >= 0 && y < kChunkSize && z >= 0 &&
               z < kChunkSize;
    }

    [[nodiscard]] content::BlockId get(int x, int y, int z) const
    {
        const std::size_t i = index(x, y, z);
        return m_blocks ? m_blocks->at(i) : m_fill;
    }

    // Marks the chunk dirty (needs remeshing) if the block changes.
    void set(int x, int y, int z, content::BlockId id);

    // Makes every block `id` and releases the block array. Marks the chunk
    // dirty.
    void fill(content::BlockId id);

    // Replaces every block with `blocks`, laid out like the chunk's own array
    // (x fastest, then z, then y). Stays a uniform chunk when they are all the
    // same. Marks the chunk dirty.
    void assign(std::span<const content::BlockId, kChunkVolume> blocks);

    // A copy that stays unchanged however this chunk is edited afterwards.
    [[nodiscard]] Chunk snapshot() const { return *this; }

    // True while the chunk is stored as a single block type.
    [[nodiscard]] bool isUniform() const { return m_blocks == nullptr; }

    // "Solid" here means "not air", so water counts.
    [[nodiscard]] bool isEmpty() const { return m_solidCount == 0; }

    [[nodiscard]] bool isFull() const { return m_solidCount == kChunkVolume; }

    [[nodiscard]] int solidCount() const { return m_solidCount; }

    [[nodiscard]] const ChunkPos& position() const { return m_position; }

    [[nodiscard]] bool isDirty() const { return m_dirty; }

    void markDirty() { m_dirty = true; }

    void clearDirty() { m_dirty = false; }

private:
    [[nodiscard]] static constexpr std::size_t index(int x, int y, int z)
    {
        return static_cast<std::size_t>(x) +
               (static_cast<std::size_t>(z) * kChunkSize) +
               (static_cast<std::size_t>(y) * kChunkSize * kChunkSize);
    }

    using Blocks = std::array<content::BlockId, kChunkVolume>;

    // Makes the block array this chunk's own, creating it (filled with m_fill)
    // if there is none, or copying it if a snapshot may still share it.
    void ownBlocks();

    // Null while every block is m_fill. Shared with snapshots; see above.
    std::shared_ptr<Blocks> m_blocks;
    content::BlockId m_fill = content::kAir;
    ChunkPos m_position;
    int m_solidCount = 0;
    bool m_dirty = true;
};

// A chunk and the chunks around it, as they were at one moment (see
// Chunk::snapshot), for another thread to read.
struct ChunkSnapshot
{
    Chunk chunk;
    // Indexed by Face; empty where nothing is loaded.
    std::array<std::optional<Chunk>, content::kFaceCount> neighbours;
    // Faces on the closed edge of the world, where nothing will ever be loaded.
    std::array<bool, content::kFaceCount> sealed{};
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_CHUNK_HPP
