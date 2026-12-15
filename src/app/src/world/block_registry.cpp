#include "world/block_registry.hpp"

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

namespace ekrixi::world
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

} // namespace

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

std::size_t BlockRegistry::load(const std::string& relDir)
{
    const char* base = SDL_GetBasePath();
    const std::string dir = std::string(base != nullptr ? base : "") + relDir;

    int count = 0;
    char** entries = SDL_GlobDirectory(dir.c_str(), "*.json", 0, &count);
    if (entries == nullptr)
    {
        SDL_Log("Failed to list blocks in %s: %s", dir.c_str(), SDL_GetError());
        return 0;
    }
    const std::span<char* const> listing(entries,
                                         static_cast<std::size_t>(count));
    std::vector<std::string> files(listing.begin(), listing.end());
    SDL_free(static_cast<void*>(entries));

    // Sorted so ids don't depend on directory order.
    std::ranges::sort(files);

    std::size_t loaded = 0;
    for (const std::string& file : files)
    {
        std::string path = dir;
        path += '/';
        path += file;
        const FileData text = readFile(path);
        if (text.data == nullptr)
        {
            SDL_Log("Failed to read block %s: %s", path.c_str(),
                    SDL_GetError());
            continue;
        }

        const Json json = Json::parse(
            std::string_view(static_cast<const char*>(text.data.get()),
                             text.size),
            nullptr, false);
        const auto textures =
            json.is_object() ? json.find("textures") : json.end();
        if (!json.is_object() || textures == json.end() ||
            !textures->is_object())
        {
            SDL_Log("Skipping block %s: not a JSON object with \"textures\"",
                    path.c_str());
            continue;
        }

        Block block;
        block.name =
            file.substr(0, file.size() - std::string_view(".json").size());
        for (const Face face : kAllFaces)
        {
            const std::string* texture = findFaceTexture(*textures, face);
            U16 layer = kMissingLayer;
            if (texture != nullptr)
            {
                layer = internTexture(*texture);
            }
            else
            {
                SDL_Log("Block %s has no texture for face %s",
                        block.name.c_str(),
                        kFaceKeys.at(static_cast<std::size_t>(face)));
            }
            block.layers.at(static_cast<std::size_t>(face)) = layer;
        }

        const auto shapeName = json.find("shape");
        const bool hex = shapeName != json.end() && shapeName->is_string() &&
                         shapeName->get<std::string>() == "hex";
        m_hex.push_back(hex);
        const auto opaque = json.find("opaque");
        m_opaque.push_back(!hex &&
                           (opaque == json.end() || !opaque->is_boolean() ||
                            opaque->get<bool>()));
        const auto breakable = json.find("hand_breakable");
        m_handBreakable.push_back(breakable == json.end() ||
                                  !breakable->is_boolean() ||
                                  breakable->get<bool>());
        const auto crownNames = crownTextures(json);
        m_crown.push_back(
            crownNames ? std::optional(CrownLayers{
                             .bark = internTexture(crownNames->first),
                             .leaves = internTexture(crownNames->second)})
                       : std::nullopt);
        const auto solid = json.find("solid");
        m_solid.push_back(solid == json.end() || !solid->is_boolean() ||
                          solid->get<bool>());
        m_blocks.push_back(std::move(block));
        ++loaded;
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

} // namespace ekrixi::world
