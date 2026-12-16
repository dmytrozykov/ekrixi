#include "settings/settings.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <span>
#include <string>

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

// Leaves `value` alone when `key` isn't an integer.
void readInt(const nlohmann::json& json, const char* key, int min, int max,
             int& value)
{
    const auto it = json.find(key);
    if (it != json.end() && it->is_number_integer())
    {
        value = std::clamp(it->get<int>(), min, max);
    }
}

// Leaves `value` alone when `key` isn't a number.
void readFloat(const nlohmann::json& json, const char* key, float& value)
{
    const auto it = json.find(key);
    if (it != json.end() && it->is_number())
    {
        value = it->get<float>();
    }
}

void parseParticleQuality(const nlohmann::json& json, Settings& settings)
{
    const auto it = json.find("particleQuality");
    if (it == json.end() || !it->is_string())
    {
        return;
    }
    const std::string quality = it->get<std::string>();
    if (quality == "high")
    {
        settings.particleQuality = ParticleQuality::High;
    }
    else if (quality == "medium")
    {
        settings.particleQuality = ParticleQuality::Medium;
    }
    else
    {
        settings.particleQuality = ParticleQuality::Low;
    }
}

void parseDetail(const nlohmann::json& json, Settings& settings)
{
    const auto lodIt = json.find("lodQuality");
    if (lodIt != json.end() && lodIt->is_string())
    {
        settings.setLodQuality(parseDetailQuality(lodIt->get<std::string>()));
    }
    const auto vegetationIt = json.find("vegetationQuality");
    if (vegetationIt != json.end() && vegetationIt->is_string())
    {
        settings.setVegetationQuality(
            parseDetailQuality(vegetationIt->get<std::string>()));
    }
}

void parseKeys(const nlohmann::json& json, Settings& settings)
{
    const auto keysIt = json.find("keys");
    if (keysIt == json.end() || !keysIt->is_object())
    {
        return;
    }
    for (std::size_t i = 0; i < kKeyActionCount; ++i)
    {
        const auto it = keysIt->find(kKeyActionLabels.at(i));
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

void parseGraphics(const nlohmann::json& json, Settings& settings)
{
    const auto monitorIt = json.find("monitor");
    if (monitorIt != json.end() && monitorIt->is_string())
    {
        settings.monitor = monitorIt->get<std::string>();
    }
    const auto apiIt = json.find("graphicsApi");
    if (apiIt != json.end() && apiIt->is_string())
    {
        settings.graphicsApi = parseGraphicsApi(apiIt->get<std::string>());
    }
    int vendorId = 0;
    int deviceId = 0;
    readInt(json, "gpuVendorId", 0, UINT16_MAX, vendorId);
    readInt(json, "gpuDeviceId", 0, UINT16_MAX, deviceId);
    settings.gpu = {.vendorId = static_cast<core::U16>(vendorId),
                    .deviceId = static_cast<core::U16>(deviceId)};
}

std::vector<SDL_DisplayID> displays()
{
    int count = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    std::vector<SDL_DisplayID> result;
    if (ids != nullptr)
    {
        const std::span found(ids, static_cast<std::size_t>(count));
        result.assign(found.begin(), found.end());
    }
    SDL_free(ids);
    return result;
}

std::string displayName(SDL_DisplayID display)
{
    const char* name = SDL_GetDisplayName(display);
    return name != nullptr ? name : "";
}

} // namespace

std::vector<std::string> Settings::monitorNames()
{
    std::vector<std::string> names;
    for (const SDL_DisplayID display : displays())
    {
        names.push_back(displayName(display));
    }
    return names;
}

SDL_DisplayID Settings::displayId() const
{
    if (!monitor.empty())
    {
        for (const SDL_DisplayID display : displays())
        {
            if (displayName(display) == monitor)
            {
                return display;
            }
        }
    }
    return SDL_GetPrimaryDisplay();
}

std::vector<std::pair<int, int>>
Settings::supportedResolutions(SDL_DisplayID display)
{
    std::vector<std::pair<int, int>> resolutions;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &count);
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

    readInt(json, "renderDistance", Settings::kMinRenderDistance,
            Settings::kMaxRenderDistance, settings.renderDistance);
    parseScreenMode(json, settings);
    readInt(json, "width", Settings::kMinWindowSize, Settings::kMaxWindowSize,
            settings.width);
    readInt(json, "height", Settings::kMinWindowSize, Settings::kMaxWindowSize,
            settings.height);
    readInt(json, "workerThreads", 0, Settings::kMaxWorkerThreads,
            settings.workerThreads);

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

    parseParticleQuality(json, settings);
    parseDetail(json, settings);
    readFloat(json, "nearClip", settings.nearClip);
    readFloat(json, "farClip", settings.farClip);
    parseKeys(json, settings);
    parseGraphics(json, settings);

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
    for (std::size_t i = 0; i < kKeyActionCount; ++i)
    {
        keysJson[kKeyActionLabels.at(i)] = SDL_GetScancodeName(keys.keys.at(i));
    }

    std::string qualityStr = "low";
    if (particleQuality == ParticleQuality::High)
    {
        qualityStr = "high";
    }
    else if (particleQuality == ParticleQuality::Medium)
    {
        qualityStr = "medium";
    }

    file << nlohmann::json{{"renderDistance", renderDistance},
                           {"screenMode", screenModeStr},
                           {"width", width},
                           {"height", height},
                           {"monitor", monitor},
                           {"graphicsApi", graphicsApiKey(graphicsApi)},
                           {"gpuVendorId", gpu.vendorId},
                           {"gpuDeviceId", gpu.deviceId},
                           {"workerThreads", workerThreads},
                           {"vsync", vsync},
                           {"leafStyle",
                            leafStyle == world_renderer::LeafStyle::Mesh
                                ? "mesh"
                                : "texture"},
                           {"particleQuality", qualityStr},
                           {"lodQuality", detailQualityKey(lodQuality)},
                           {"vegetationQuality",
                            detailQualityKey(vegetationQuality)},
                           {"nearClip", nearClip},
                           {"farClip", farClip},
                           {"keys", keysJson}}
                .dump(2)
         << '\n';
}

} // namespace ekrixi
