#ifndef EKRIXI_CONTENT_BLOCK_REGISTRY_HPP
#define EKRIXI_CONTENT_BLOCK_REGISTRY_HPP

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "content/block.hpp"
#include "core/core.hpp"

namespace ekrixi::content
{

// One kind of item and how many of it a recipe takes.
struct Ingredient
{
    BlockId item = kAir;
    core::U8 count = 1;
};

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
// "shape": "pebble", "stick" or "grass" makes a small thing lying in its cell
// (never opaque, and not solid unless the file says so). More keys:
//   "label": name shown in hints (default: the file name);
//   "icon": texture shown in inventory slots (default: the top face);
//   "pickup": true: a right click takes it straight into the inventory;
//   "placeable": false: the item can't be placed as a block;
//   "replaceable": true: placing a block may overwrite it (tall grass);
//   "break_seconds": how long holding the button takes to break it;
//   "drops": {"item": <block name>, "chance": 0..1}: what breaking it gives
//     (default: itself, always);
//   "needs_support": true: it goes when the block under it does;
//   "sprite": true: as an item in the world it is a thick flat picture of its
//     icon, not a cube;
//   "material": "wood", "stone", "soil" or "plant": what the block is made of,
//     which tools work on it;
//   "tool": {"material": <material>, "speed": <factor>}: as the held item,
//     breaks blocks of that material <factor> times faster, and makes ones
//     that can't be broken by hand (trunks) breakable;
//   "max_stack": most of the item in one inventory slot (default 64);
//   "recipe": {<item name>: <count>, ...}: what crafting one of it takes;
//   "drops": {..., "tool_chance": 0..1}: the chance used instead of "chance"
//     when the held tool matches the block's material.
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

    // Whether the block is drawn as a small prop (see isProp).
    [[nodiscard]] bool isProp(BlockId id) const
    {
        return content::isProp(shape(id));
    }

    // Air is a cube, as far as anyone asking is concerned.
    [[nodiscard]] BlockShape shape(BlockId id) const
    {
        return id < m_shape.size() ? m_shape[id] : BlockShape::Cube;
    }

    // Name shown in hints.
    [[nodiscard]] const std::string& label(BlockId id) const
    {
        return m_traits.at(id).label;
    }

    // Layer of the picture shown in inventory slots.
    [[nodiscard]] core::U16 iconLayer(BlockId id) const
    {
        const core::U16 icon = m_traits.at(id).icon;
        return icon != kMissingLayer ? icon : faceLayer(id, Face::PosY);
    }

    [[nodiscard]] bool isSprite(BlockId id) const
    {
        return id < m_traits.size() && m_traits[id].sprite;
    }

    [[nodiscard]] bool isPickup(BlockId id) const
    {
        return id < m_traits.size() && m_traits[id].pickup;
    }

    // Air is never placeable.
    [[nodiscard]] bool isPlaceable(BlockId id) const
    {
        return id != kAir && id < m_traits.size() && m_traits[id].placeable;
    }

    // Air is replaceable too.
    [[nodiscard]] bool isReplaceable(BlockId id) const
    {
        return id == kAir || (id < m_traits.size() && m_traits[id].replaceable);
    }

    [[nodiscard]] bool needsSupport(BlockId id) const
    {
        return id < m_traits.size() && m_traits[id].needsSupport;
    }

    // Seconds holding the button takes to break the block.
    [[nodiscard]] core::F32 breakSeconds(BlockId id) const
    {
        return id < m_traits.size() ? m_traits[id].breakSeconds : 1.0F;
    }

    // Seconds breaking `block` takes with `held` in hand; nothing if it can't
    // be broken that way (a trunk without an axe).
    [[nodiscard]] std::optional<core::F32> breakSeconds(BlockId block,
                                                        BlockId held) const
    {
        const bool tool = toolFits(block, held);
        if (!tool && !isHandBreakable(block))
        {
            return std::nullopt;
        }
        return tool ? breakSeconds(block) / m_traits.at(held).toolSpeed
                    : breakSeconds(block);
    }

    // What breaking `id` with `held` in hand gives, if `roll` (0..1) is below
    // its chance; kAir otherwise.
    [[nodiscard]] BlockId drop(BlockId id, core::F32 roll,
                               BlockId held = kAir) const
    {
        if (id >= m_traits.size())
        {
            return kAir;
        }
        const Traits& traits = m_traits[id];
        const core::F32 chance =
            toolFits(id, held) && traits.toolDropChance >= 0
                ? traits.toolDropChance
                : traits.dropChance;
        return roll < chance ? traits.dropItem : kAir;
    }

    // Most of `id` one inventory slot holds.
    [[nodiscard]] core::U8 maxStack(BlockId id) const
    {
        return id < m_traits.size() ? m_traits[id].maxStack : core::U8{64};
    }

    // What crafting one of `id` takes; empty if it can't be crafted.
    [[nodiscard]] std::span<const Ingredient> recipe(BlockId id) const
    {
        return id < m_traits.size()
                   ? std::span<const Ingredient>(m_traits[id].recipe)
                   : std::span<const Ingredient>();
    }

    // The box the block fills in its cell, for the outline: min then max, in
    // cell units.
    struct Bounds
    {
        std::array<core::F32, 3> min{0.0F, 0.0F, 0.0F};
        std::array<core::F32, 3> max{1.0F, 1.0F, 1.0F};
    };

    [[nodiscard]] Bounds bounds(BlockId id) const;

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

    struct Traits
    {
        std::string label = "air";
        core::U16 icon = kMissingLayer; // kMissingLayer: the top face
        bool pickup = false;
        bool placeable = true;
        bool replaceable = false;
        bool needsSupport = false;
        bool sprite = false;
        core::F32 breakSeconds = 1.0F;
        BlockId dropItem = kAir;
        core::F32 dropChance = 1.0F;
        core::F32 toolDropChance = -1.0F; // negative: same as dropChance
        std::string material;             // empty: none
        std::string toolMaterial;         // empty: not a tool
        core::F32 toolSpeed = 1.0F;
        core::U8 maxStack = 64;
        std::vector<Ingredient> recipe;
    };

    static Traits airTraits()
    {
        Traits traits;
        traits.placeable = false;
        traits.replaceable = true;
        traits.dropChance = 0.0F;
        return traits;
    }

    // Whether `held` is a tool for the material of `block`.
    [[nodiscard]] bool toolFits(BlockId block, BlockId held) const
    {
        return block < m_traits.size() && held < m_traits.size() &&
               !m_traits[block].material.empty() &&
               m_traits[block].material == m_traits[held].toolMaterial;
    }

    core::U16 internTexture(const std::string& name);

    // The steps of load() for one block file.
    std::array<core::U16, kFaceCount>
    internFaces(const nlohmann::json& textures, const std::string& name);
    void addProperties(const nlohmann::json& json);
    Traits readTraits(const nlohmann::json& json, const std::string& name);

    // Index 0 is air.
    std::vector<Block> m_blocks{Block{.name = "air", .layers = {}}};
    std::vector<std::string> m_textureNames;
    // Indexed by BlockId; air is not opaque.
    std::vector<bool> m_opaque{false};
    // Indexed by BlockId; air is not solid.
    std::vector<bool> m_solid{false};
    // Indexed by BlockId.
    std::vector<BlockShape> m_shape{BlockShape::Cube};
    // Indexed by BlockId.
    std::vector<Traits> m_traits{airTraits()};
    // Indexed by BlockId.
    std::vector<bool> m_handBreakable{false};
    // Indexed by BlockId.
    std::vector<std::optional<CrownLayers>> m_crown{std::nullopt};
};

} // namespace ekrixi::content

#endif // EKRIXI_CONTENT_BLOCK_REGISTRY_HPP
