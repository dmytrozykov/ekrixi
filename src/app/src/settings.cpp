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

        const auto screenModeIt = json.find("screenMode");
        if (screenModeIt != json.end() && screenModeIt->is_string())
        {
            const std::string mode = screenModeIt->get<std::string>();
            if (mode == "fullscreen")
            {
                settings.screenMode = ScreenMode::Fullscreen;
            }
            else if (mode == "fullscreenWindowed")
            {
                settings.screenMode = ScreenMode::FullscreenWindowed;
            }
        }

        const auto widthIt = json.find("width");
        if (widthIt != json.end() && widthIt->is_number_integer())
        {
            settings.width = widthIt->get<int>();
        }

        const auto heightIt = json.find("height");
        if (heightIt != json.end() && heightIt->is_number_integer())
        {
            settings.height = heightIt->get<int>();
        }

        const auto vsyncIt = json.find("vsync");
        if (vsyncIt != json.end() && vsyncIt->is_boolean())
        {
            settings.vsync = vsyncIt->get<bool>();
        }

        const auto nearClipIt = json.find("nearClip");
        if (nearClipIt != json.end() && nearClipIt->is_number())
        {
            settings.nearClip = nearClipIt->get<float>();
        }

        const auto farClipIt = json.find("farClip");
        if (farClipIt != json.end() && farClipIt->is_number())
        {
            settings.farClip = farClipIt->get<float>();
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

    std::string screenModeStr = "windowed";
    if (screenMode == ScreenMode::Fullscreen)
    {
        screenModeStr = "fullscreen";
    }
    else if (screenMode == ScreenMode::FullscreenWindowed)
    {
        screenModeStr = "fullscreenWindowed";
    }

    file << nlohmann::json{
        {"renderDistance", renderDistance},
        {"screenMode", screenModeStr},
        {"width", width},
        {"height", height},
        {"vsync", vsync},
        {"nearClip", nearClip},
        {"farClip", farClip}
    }.dump(2) << '\n';
}

} // namespace ekrixi
