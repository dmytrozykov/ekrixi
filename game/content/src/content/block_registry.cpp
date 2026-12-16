#include "content/block_registry.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

namespace ekrixi::content
{

namespace
{

using core::U16;
using Json = nlohmann::json;

// Texture key for each face, in Face order.
constexpr std::array<const char*, kFaceCount> kFaceKeys = {
    "east", "west", "top", "bottom", "north", "south"};

bool isHorizontal(Face face)
{
    return axis(face) != 1;
}

// Most specific key wins: the face's own, then "side", then "all". Returns
// nullptr when there is none.
const std::string* findFaceTexture(const Json& textures, Face face)
{
    const auto lookup = [&textures](const char* key) -> const std::string*
    {
        const auto it = textures.find(key);
        return it != textures.end() ? it->get_ptr<const std::string*>()
                                    : nullptr;
    };

    if (const std::string* own =
            lookup(kFaceKeys.at(static_cast<std::size_t>(face)));
        own != nullptr)
    {
        return own;
    }
    if (isHorizontal(face))
    {
        if (const std::string* side = lookup("side"); side != nullptr)
        {
            return side;
        }
    }
    return lookup("all");
}

using core::FileData;
using core::readFile;

// The bark and leaf texture names of a block's "crown", if it has a valid one.
std::optional<std::pair<std::string, std::string>>
crownTextures(const Json& block)
{
    const auto crown = block.find("crown");
    if (crown == block.end() || !crown->is_object())
    {
        return std::nullopt;
    }
    const auto bark = crown->find("bark");
    const auto leaves = crown->find("leaves");
    if (bark == crown->end() || !bark->is_string() || leaves == crown->end() ||
        !leaves->is_string())
    {
        return std::nullopt;
    }
    return std::pair{bark->get<std::string>(), leaves->get<std::string>()};
}

BlockShape parseShape(const std::string& name)
{
    if (name == "hex")
    {
        return BlockShape::HexPrism;
    }
    if (name == "pebble")
    {
        return BlockShape::Pebble;
    }
    if (name == "stick")
    {
        return BlockShape::Stick;
    }
    if (name == "grass")
    {
        return BlockShape::Grass;
    }
    return BlockShape::Cube;
}

std::optional<std::string> readString(const Json& json, const char* key)
{
    const auto it = json.find(key);
    if (it == json.end() || !it->is_string())
    {
        return std::nullopt;
    }
    return it->get<std::string>();
}

bool readBool(const Json& json, const char* key, bool fallback)
{
    const auto it = json.find(key);
    return it != json.end() && it->is_boolean() ? it->get<bool>() : fallback;
}

// The .json files in `dir`, sorted so ids don't depend on directory order.
std::vector<std::string> listBlockFiles(const std::string& dir)
{
    int count = 0;
    char** entries = SDL_GlobDirectory(dir.c_str(), "*.json", 0, &count);
    if (entries == nullptr)
    {
        SDL_Log("Failed to list blocks in %s: %s", dir.c_str(), SDL_GetError());
        return {};
    }
    const std::span<char* const> listing(entries,
                                         static_cast<std::size_t>(count));
    std::vector<std::string> files(listing.begin(), listing.end());
    SDL_free(static_cast<void*>(entries));
    std::ranges::sort(files);
    return files;
}

// The block file's contents, if it is a JSON object with "textures".
std::optional<Json> readBlockFile(const std::string& path)
{
    const FileData text = readFile(path);
    if (text.data == nullptr)
    {
        SDL_Log("Failed to read block %s: %s", path.c_str(), SDL_GetError());
        return std::nullopt;
    }
    Json json = Json::parse(
        std::string_view(static_cast<const char*>(text.data.get()), text.size),
        nullptr, false);
    const auto textures = json.is_object() ? json.find("textures") : json.end();
    if (!json.is_object() || textures == json.end() || !textures->is_object())
    {
        SDL_Log("Skipping block %s: not a JSON object with \"textures\"",
                path.c_str());
        return std::nullopt;
    }
    return std::optional<Json>(std::in_place, std::move(json));
}

// The items a block's "recipe" names, and how many of each.
std::vector<std::pair<std::string, core::U8>> readRecipe(const Json& block)
{
    std::vector<std::pair<std::string, core::U8>> names;
    if (const auto recipe = block.find("recipe");
        recipe != block.end() && recipe->is_object())
    {
        for (const auto& [item, amount] : recipe->items())
        {
            if (amount.is_number_integer())
            {
                names.emplace_back(item, static_cast<core::U8>(std::clamp(
                                             amount.get<int>(), 1, 255)));
            }
        }
    }
    return names;
}

// What the block named `name` drops: itself unless "drops" says otherwise.
std::string readDropName(const Json& block, const std::string& name)
{
    const auto drops = block.find("drops");
    if (drops != block.end() && drops->is_object())
    {
        return readString(*drops, "item").value_or("");
    }
    return name;
}

} // namespace

BlockRegistry::Bounds BlockRegistry::bounds(BlockId id) const
{
    switch (shape(id))
    {
    case BlockShape::Pebble:
        return {.min = {0.2F, 0.0F, 0.2F}, .max = {0.8F, 0.25F, 0.8F}};
    case BlockShape::Stick:
        return {.min = {0.05F, 0.0F, 0.05F}, .max = {0.95F, 0.12F, 0.95F}};
    case BlockShape::Grass:
        return {.min = {0.15F, 0.0F, 0.15F}, .max = {0.85F, 0.9F, 0.85F}};
    case BlockShape::Cube:
    case BlockShape::HexPrism:
        break;
    }
    return {};
}

U16 BlockRegistry::internTexture(const std::string& name)
{
    const auto it =
        std::ranges::find(m_textureNames.begin(), m_textureNames.end(), name);
    if (it != m_textureNames.end())
    {
        return static_cast<U16>((it - m_textureNames.begin()) + 1);
    }

    m_textureNames.push_back(name);
    return static_cast<U16>(m_textureNames.size()); // index + 1
}

std::array<U16, kFaceCount> BlockRegistry::internFaces(const Json& textures,
                                                       const std::string& name)
{
    std::array<U16, kFaceCount> layers{};
    for (const Face face : kAllFaces)
    {
        const std::string* texture = findFaceTexture(textures, face);
        U16 layer = kMissingLayer;
        if (texture != nullptr)
        {
            layer = internTexture(*texture);
        }
        else
        {
            SDL_Log("Block %s has no texture for face %s", name.c_str(),
                    kFaceKeys.at(static_cast<std::size_t>(face)));
        }
        layers.at(static_cast<std::size_t>(face)) = layer;
    }
    return layers;
}

void BlockRegistry::addProperties(const Json& json)
{
    const auto shapeName = json.find("shape");
    const BlockShape shape = shapeName != json.end() && shapeName->is_string()
                                 ? parseShape(shapeName->get<std::string>())
                                 : BlockShape::Cube;
    m_shape.push_back(shape);
    const bool cube = shape == BlockShape::Cube;
    m_opaque.push_back(cube && readBool(json, "opaque", true));
    m_handBreakable.push_back(readBool(json, "hand_breakable", true));
    const auto crownNames = crownTextures(json);
    m_crown.push_back(crownNames
                          ? std::optional(CrownLayers{
                                .bark = internTexture(crownNames->first),
                                .leaves = internTexture(crownNames->second)})
                          : std::nullopt);
    m_solid.push_back(readBool(json, "solid", !content::isProp(shape)));
}

BlockRegistry::Traits BlockRegistry::readTraits(const Json& json,
                                                const std::string& name)
{
    Traits traits;
    traits.label = readString(json, "label").value_or(name);
    if (const auto icon = readString(json, "icon"))
    {
        traits.icon = internTexture(*icon);
    }
    traits.pickup = readBool(json, "pickup", false);
    traits.placeable = readBool(json, "placeable", true);
    traits.replaceable = readBool(json, "replaceable", false);
    traits.needsSupport = readBool(json, "needs_support", false);
    traits.sprite = readBool(json, "sprite", false);
    const auto seconds = json.find("break_seconds");
    if (seconds != json.end() && seconds->is_number())
    {
        traits.breakSeconds = seconds->get<core::F32>();
    }
    traits.material = readString(json, "material").value_or("");
    if (const auto tool = json.find("tool");
        tool != json.end() && tool->is_object())
    {
        traits.toolMaterial = readString(*tool, "material").value_or("");
        const auto speed = tool->find("speed");
        if (speed != tool->end() && speed->is_number())
        {
            traits.toolSpeed = std::max(0.01F, speed->get<core::F32>());
        }
    }
    if (const auto stack = json.find("max_stack");
        stack != json.end() && stack->is_number_integer())
    {
        traits.maxStack =
            static_cast<core::U8>(std::clamp(stack->get<int>(), 1, 255));
    }
    if (const auto drops = json.find("drops");
        drops != json.end() && drops->is_object())
    {
        const auto chance = drops->find("chance");
        traits.dropChance = chance != drops->end() && chance->is_number()
                                ? chance->get<core::F32>()
                                : 1.0F;
        const auto toolChance = drops->find("tool_chance");
        if (toolChance != drops->end() && toolChance->is_number())
        {
            traits.toolDropChance = toolChance->get<core::F32>();
        }
    }
    return traits;
}

std::size_t BlockRegistry::load(const std::string& relDir)
{
    const char* base = SDL_GetBasePath();
    const std::string dir = std::string(base != nullptr ? base : "") + relDir;

    std::size_t loaded = 0;
    const std::size_t firstNew = m_blocks.size();
    std::vector<std::string> dropNames;
    std::vector<std::vector<std::pair<std::string, core::U8>>> recipeNames;
    for (const std::string& file : listBlockFiles(dir))
    {
        std::string path = dir;
        path += '/';
        path += file;
        const std::optional<Json> json = readBlockFile(path);
        if (!json)
        {
            continue;
        }

        Block block;
        block.name =
            file.substr(0, file.size() - std::string_view(".json").size());
        block.layers = internFaces(json->at("textures"), block.name);
        addProperties(*json);
        m_traits.push_back(readTraits(*json, block.name));
        recipeNames.push_back(readRecipe(*json));
        dropNames.push_back(readDropName(*json, block.name));
        m_blocks.push_back(std::move(block));
        ++loaded;
    }

    // Drops name other blocks, which are all known now.
    for (std::size_t i = 0; i < dropNames.size(); ++i)
    {
        m_traits.at(firstNew + i).dropItem = find(dropNames.at(i));
        for (const auto& [item, amount] : recipeNames.at(i))
        {
            const BlockId id = find(item);
            if (id == kAir)
            {
                SDL_Log("Recipe of %s names unknown item %s",
                        m_blocks.at(firstNew + i).name.c_str(), item.c_str());
                m_traits.at(firstNew + i).recipe.clear();
                break;
            }
            m_traits.at(firstNew + i)
                .recipe.push_back({.item = id, .count = amount});
        }
    }

    SDL_Log("Loaded %zu blocks, %zu textures", loaded, m_textureNames.size());
    return loaded;
}

BlockId BlockRegistry::find(std::string_view name) const
{
    for (std::size_t i = 1; i < m_blocks.size(); ++i)
    {
        if (m_blocks.at(i).name == name)
        {
            return static_cast<BlockId>(i);
        }
    }
    return kAir;
}

const std::string& BlockRegistry::name(BlockId id) const
{
    return m_blocks.at(id).name;
}

U16 BlockRegistry::faceLayer(BlockId id, Face face) const
{
    return m_blocks.at(id).layers.at(static_cast<std::size_t>(face));
}

} // namespace ekrixi::content
