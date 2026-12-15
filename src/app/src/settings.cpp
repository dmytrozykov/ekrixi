#include "settings.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

namespace ekrixi
{

namespace
{

constexpr int kMinRenderDistance = 2;
constexpr int kMaxRenderDistance = 16;

// <user data dir>/settings.json: %APPDATA% on Windows, ~/.local/share on
// Linux, ~/Library/Application Support on macOS. Empty if there is none.
std::filesystem::path settingsPath()
{
    char* dir = SDL_GetPrefPath("ekrixi", "ekrixi");
    if (dir == nullptr)
    {
        return {};
    }
    std::filesystem::path path = std::filesystem::path(dir) / "settings.json";
    SDL_free(dir);
    return path;
}

} // namespace

Settings Settings::load()
{
    Settings settings;
    const std::filesystem::path path = settingsPath();
    std::ifstream file(path);
    if (path.empty() || !file)
    {
        return settings;
    }
    const auto json = nlohmann::json::parse(file, nullptr, false);
    if (json.is_object())
    {
        const auto it = json.find("renderDistance");
        if (it != json.end() && it->is_number_integer())
        {
            settings.renderDistance = std::clamp(
                it->get<int>(), kMinRenderDistance, kMaxRenderDistance);
        }
    }
    return settings;
}

void Settings::save() const
{
    const std::filesystem::path path = settingsPath();
    std::ofstream file(path);
    if (path.empty() || !file)
    {
        SDL_Log("Could not write settings to %s", path.string().c_str());
        return;
    }
    file << nlohmann::json{{"renderDistance", renderDistance}}.dump(2) << '\n';
}

} // namespace ekrixi
