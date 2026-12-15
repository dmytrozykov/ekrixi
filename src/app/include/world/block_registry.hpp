#ifndef EKRIXI_WORLD_BLOCK_REGISTRY_HPP
#define EKRIXI_WORLD_BLOCK_REGISTRY_HPP

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/core.hpp"
#include "world/block.hpp"

namespace ekrixi::world
{

// The set of block types, loaded from data files so content can be added
// without touching C++. Every <name>.json in the directory is one block:
//
//   { "textures": { "top": "grass_top", "bottom": "dirt", "side": "grass_side"
//   } }
//
// Blocks are opaque unless the file says "opaque": false (water). Opaque
// blocks hide the faces of their neighbours; other blocks show their faces
// toward everything but themselves and opaque blocks. Blocks are solid (the
// player can't walk through them) unless the file says "solid": false (water).
// "shape": "hex" makes a hexagonal prism instead of a cube (it never counts
// as opaque, as it doesn't fill its cell). "hand_breakable": false makes a
// block that holding the button never breaks (trunks).
// "crown": {"bark": <texture>, "leaves": <texture>} makes the top of a column
// of this block grow branches and leaves (see world/tree_crown.hpp).
//
// Face keys, most specific first: east (+X), west (-X), top (+Y), bottom (-Y),
// north (+Z), south (-Z), then "side" (the four horizontal faces), then "all".
// A texture name refers to assets/textures/blocks/<name>.ktx. A face with no
// texture uses the "missing" layer.
//
// Block ids are handed out in file name order, starting at 1 (0 is air). They
// only live for this run; anything saved to disk later must store block names
// (a name <-> id palette) rather than raw ids.
class BlockRegistry
{
public:
    // Layer of the block texture array that holds the "missing texture" image.
    static constexpr core::U16 kMissingLayer = 0;

    // `relDir` is relative to the executable directory, e.g. "assets/blocks".
    // Files that fail to parse are logged and skipped. Returns the number of
    // blocks loaded.
    std::size_t load(const std::string& relDir);

    // kAir when there is no block with that name.
    [[nodiscard]] BlockId find(std::string_view name) const;

    [[nodiscard]] const std::string& name(BlockId id) const;

    // One more than the highest block id (air counts).
    [[nodiscard]] std::size_t blockCount() const { return m_blocks.size(); }

    // Layer in the block texture array shown on `face` of block `id`.
    [[nodiscard]] core::U16 faceLayer(BlockId id, Face face) const;

    // Opaque blocks hide the faces of their neighbours. Air never is, and
    // neither is a block that isn't a cube.
    [[nodiscard]] bool isOpaque(BlockId id) const
    {
        return id < m_opaque.size() && m_opaque[id];
    }

    // Solid blocks stop the player. Air never is.
    [[nodiscard]] bool isSolid(BlockId id) const
    {
        return id < m_solid.size() && m_solid[id];
    }

    // See-through blocks that are drawn (water), as opposed to air.
    [[nodiscard]] bool isTranslucent(BlockId id) const
    {
        return id != kAir && !isOpaque(id) && shape(id) == BlockShape::Cube;
    }

    // Air is a cube, as far as anyone asking is concerned.
    [[nodiscard]] BlockShape shape(BlockId id) const
    {
        return id < m_hex.size() && m_hex[id] ? BlockShape::HexPrism
                                              : BlockShape::Cube;
    }

    // False for blocks that holding the button doesn't break. Air never is.
    [[nodiscard]] bool isHandBreakable(BlockId id) const
    {
        return id != kAir && id < m_handBreakable.size() && m_handBreakable[id];
    }

    // Layers of the textures of the branches and leaves that grow from the top
    // of a trunk of this block, if it has a "crown".
    struct CrownLayers
    {
        core::U16 bark = kMissingLayer;
        core::U16 leaves = kMissingLayer;
    };

    [[nodiscard]] std::optional<CrownLayers> crown(BlockId id) const
    {
        return id < m_crown.size() ? m_crown[id] : std::nullopt;
    }

    // Texture names in layer order: textureNames()[i] is layer i + 1.
    [[nodiscard]] const std::vector<std::string>& textureNames() const
    {
        return m_textureNames;
    }

private:
    struct Block
    {
        std::string name;
        std::array<core::U16, kFaceCount> layers{};
    };

    core::U16 internTexture(const std::string& name);

    // Index 0 is air.
    std::vector<Block> m_blocks{Block{.name = "air", .layers = {}}};
    std::vector<std::string> m_textureNames;
    // Indexed by BlockId; air is not opaque.
    std::vector<bool> m_opaque{false};
    // Indexed by BlockId; air is not solid.
    std::vector<bool> m_solid{false};
    // Indexed by BlockId; true for hexagonal prisms.
    std::vector<bool> m_hex{false};
    // Indexed by BlockId.
    std::vector<bool> m_handBreakable{false};
    // Indexed by BlockId.
    std::vector<std::optional<CrownLayers>> m_crown{std::nullopt};
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_BLOCK_REGISTRY_HPP
