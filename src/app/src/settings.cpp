#include "settings.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <span>
#include <string>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

namespace ekrixi
{

namespace
{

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

void parseScreenMode(const nlohmann::json& json, Settings& settings)
{
    const auto it = json.find("screenMode");
    if (it != json.end() && it->is_string())
    {
        const std::string mode = it->get<std::string>();
        if (mode == "fullscreen")
        {
            settings.screenMode = ScreenMode::Fullscreen;
        }
        else if (mode == "fullscreenWindowed")
        {
            settings.screenMode = ScreenMode::FullscreenWindowed;
        }
    }
}

} // namespace

std::vector<std::pair<int, int>> Settings::supportedResolutions()
{
    std::vector<std::pair<int, int>> resolutions;
    int count = 0;
    SDL_DisplayMode** modes =
        SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &count);
    if (modes != nullptr)
    {
        for (const SDL_DisplayMode* mode :
             std::span(modes, static_cast<std::size_t>(count)))
        {
            const std::pair<int, int> size{mode->w, mode->h};
            if (std::ranges::find(resolutions, size) == resolutions.end())
            {
                resolutions.push_back(size);
            }
        }
    }
    SDL_free(static_cast<void*>(modes));
    std::ranges::sort(resolutions, std::greater<>());
    return resolutions;
}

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
    if (!json.is_object())
    {
        return settings;
    }

    const auto renderDistanceIt = json.find("renderDistance");
    if (renderDistanceIt != json.end() && renderDistanceIt->is_number_integer())
    {
        settings.renderDistance = std::clamp(renderDistanceIt->get<int>(),
                                             Settings::kMinRenderDistance,
                                             Settings::kMaxRenderDistance);
    }

    parseScreenMode(json, settings);

    const auto widthIt = json.find("width");
    if (widthIt != json.end() && widthIt->is_number_integer())
    {
        settings.width =
            std::clamp(widthIt->get<int>(), Settings::kMinWindowSize,
                       Settings::kMaxWindowSize);
    }

    const auto heightIt = json.find("height");
    if (heightIt != json.end() && heightIt->is_number_integer())
    {
        settings.height =
            std::clamp(heightIt->get<int>(), Settings::kMinWindowSize,
                       Settings::kMaxWindowSize);
    }

    const auto vsyncIt = json.find("vsync");
    if (vsyncIt != json.end() && vsyncIt->is_boolean())
    {
        settings.vsync = vsyncIt->get<bool>();
    }

    const auto leafStyleIt = json.find("leafStyle");
    if (leafStyleIt != json.end() && leafStyleIt->is_string())
    {
        settings.leafStyle = leafStyleIt->get<std::string>() == "mesh"
                                 ? world_renderer::LeafStyle::Mesh
                                 : world_renderer::LeafStyle::Texture;
    }

    const auto particlesIt = json.find("particleQuality");
    if (particlesIt != json.end() && particlesIt->is_string())
    {
        const std::string quality = particlesIt->get<std::string>();
        settings.particleQuality = quality == "high" ? ParticleQuality::High
                                   : quality == "medium"
                                       ? ParticleQuality::Medium
                                       : ParticleQuality::Low;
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

    const auto keysIt = json.find("keys");
    if (keysIt != json.end() && keysIt->is_object())
    {
        for (std::size_t i = 0; i < controls::kKeyActionCount; ++i)
        {
            const auto it = keysIt->find(controls::kKeyActionLabels[i]);
            if (it == keysIt->end() || !it->is_string())
            {
                continue;
            }
            const SDL_Scancode key =
                SDL_GetScancodeFromName(it->get<std::string>().c_str());
            if (key != SDL_SCANCODE_UNKNOWN)
            {
                settings.keys.rebind(i, key);
            }
        }
    }

    // Keep the clip planes usable: near > 0 and far beyond near.
    settings.nearClip = std::max(settings.nearClip, Settings::kMinNearClip);
    if (!(settings.farClip > settings.nearClip))
    {
        const Settings defaults;
        settings.nearClip = defaults.nearClip;
        settings.farClip = defaults.farClip;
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

    nlohmann::json keysJson = nlohmann::json::object();
    for (std::size_t i = 0; i < controls::kKeyActionCount; ++i)
    {
        keysJson[controls::kKeyActionLabels[i]] =
            SDL_GetScancodeName(keys.keys[i]);
    }

    file << nlohmann::json{{"renderDistance", renderDistance},
                           {"screenMode", screenModeStr},
                           {"width", width},
                           {"height", height},
                           {"vsync", vsync},
                           {"leafStyle",
                            leafStyle == world_renderer::LeafStyle::Mesh
                                ? "mesh"
                                : "texture"},
                           {"particleQuality",
                            particleQuality == ParticleQuality::High ? "high"
                            : particleQuality == ParticleQuality::Medium
                                ? "medium"
                                : "low"},
                           {"nearClip", nearClip},
                           {"farClip", farClip},
                           {"keys", keysJson}}
                .dump(2)
         << '\n';
}

} // namespace ekrixi
