#ifndef EKRIXI_SETTINGS_SETTINGS_HPP
#define EKRIXI_SETTINGS_SETTINGS_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "render/renderer.hpp"
#include "settings/key_bindings.hpp"
#include "world_renderer/crown_packing.hpp"
#include "world_renderer/lod.hpp"

namespace ekrixi
{

enum class ScreenMode : std::uint8_t
{
    Windowed,
    FullscreenWindowed,
    Fullscreen,
};

// Low: a few big pieces of debris, no leaves. Medium: more, smaller pieces and
// leaves near the player. High: even more pieces and leaves from further away.
enum class ParticleQuality : std::uint8_t
{
    Low,
    Medium,
    High,
};

// How far from the player, in blocks, leaves drift down from trees; 0 for none.
[[nodiscard]] constexpr int leafParticleDistance(ParticleQuality quality)
{
    switch (quality)
    {
    case ParticleQuality::Low:
        return 0;
    case ParticleQuality::Medium:
        return 32;
    case ParticleQuality::High:
        break;
    }
    return 64;
}

// The presets of the "Level of detail" and "Vegetation" settings.
enum class DetailQuality : std::uint8_t
{
    Low,
    Medium,
    High,
    VeryHigh,
};

// The names detail qualities are saved under.
[[nodiscard]] constexpr const char* detailQualityKey(DetailQuality quality)
{
    switch (quality)
    {
    case DetailQuality::Low:
        return "low";
    case DetailQuality::High:
        return "high";
    case DetailQuality::VeryHigh:
        return "veryHigh";
    case DetailQuality::Medium:
        break;
    }
    return "medium";
}

// The inverse of detailQualityKey; Medium for anything else.
[[nodiscard]] constexpr DetailQuality parseDetailQuality(std::string_view key)
{
    using enum DetailQuality;
    for (const DetailQuality quality : {Low, High, VeryHigh})
    {
        if (key == detailQualityKey(quality))
        {
            return quality;
        }
    }
    return Medium;
}

[[nodiscard]] constexpr world_renderer::LodSettings
lodPreset(DetailQuality quality)
{
    switch (quality)
    {
    case DetailQuality::Low:
        return {.renderDistance = 16,
                .levelEnd = {6, 8, 16, 32},
                .treeSparseDistance = 40.0F,
                .treeTextureDistance = 52.0F,
                .treeMediumDistance = 66.0F,
                .treeSimpleDistance = 96.0F,
                .treeSpriteDistance = 192.0F,
                .itemLowDistance = 8.0F,
                .itemFadeStart = 16.0F,
                .itemFadeEnd = 24.0F};
    case DetailQuality::High:
        return {.renderDistance = 48,
                .levelEnd = {11, 16, 32, 64},
                .treeSparseDistance = 80.0F,
                .treeTextureDistance = 104.0F,
                .treeMediumDistance = 132.0F,
                .treeSimpleDistance = 184.0F,
                .treeSpriteDistance = 352.0F,
                .itemLowDistance = 16.0F,
                .itemFadeStart = 32.0F,
                .itemFadeEnd = 48.0F};
    case DetailQuality::VeryHigh:
        return {.renderDistance = 64,
                .levelEnd = {14, 24, 48, 96},
                .treeSparseDistance = 104.0F,
                .treeTextureDistance = 132.0F,
                .treeMediumDistance = 168.0F,
                .treeSimpleDistance = 232.0F,
                .treeSpriteDistance = 448.0F,
                .itemLowDistance = 24.0F,
                .itemFadeStart = 48.0F,
                .itemFadeEnd = 64.0F};
    case DetailQuality::Medium:
        break;
    }
    return {};
}

[[nodiscard]] constexpr world_renderer::VegetationLodSettings
vegetationPreset(DetailQuality quality)
{
    switch (quality)
    {
    case DetailQuality::Low:
        return {.lowDistance = 16.0F, .fadeStart = 32.0F, .fadeEnd = 48.0F};
    case DetailQuality::High:
        return {.lowDistance = 32.0F, .fadeStart = 64.0F, .fadeEnd = 112.0F};
    case DetailQuality::VeryHigh:
        return {.lowDistance = 48.0F, .fadeStart = 96.0F, .fadeEnd = 160.0F};
    case DetailQuality::Medium:
        break;
    }
    return {};
}

// The names graphics APIs are saved under.
[[nodiscard]] constexpr const char* graphicsApiKey(render::GraphicsApi api)
{
    switch (api)
    {
    case render::GraphicsApi::Vulkan:
        return "vulkan";
    case render::GraphicsApi::Direct3D11:
        return "d3d11";
    case render::GraphicsApi::Direct3D12:
        return "d3d12";
    case render::GraphicsApi::Metal:
        return "metal";
    case render::GraphicsApi::Auto:
        break;
    }
    return "auto";
}

// The inverse of graphicsApiKey; Auto for anything else.
[[nodiscard]] constexpr render::GraphicsApi
parseGraphicsApi(std::string_view key)
{
    using enum render::GraphicsApi;
    for (const render::GraphicsApi api :
         {Vulkan, Direct3D11, Direct3D12, Metal})
    {
        if (key == graphicsApiKey(api))
        {
            return api;
        }
    }
    return Auto;
}

// Player-facing options. Owned by Game, which applies them each frame. The
// menu's settings screen edits the ones a player is meant to change; the debug
// overlay's Settings tab edits all of them, including the debug ones below.
struct Settings
{
    static constexpr int kMaxFullDetailDistance =
        world_renderer::kMaxFullDetailDistance;
    static constexpr int kMinWindowSize = 320;
    static constexpr int kMaxWindowSize = 16384;
    static constexpr float kMinNearClip = 0.01F;
    static constexpr int kMaxWorkerThreads = 64;

    // The saved presets, and the values in use. setLodQuality and
    // setVegetationQuality keep them in step; the debug overlay tunes the
    // values for the session.
    DetailQuality lodQuality = DetailQuality::Medium;
    world_renderer::LodSettings lod;
    DetailQuality vegetationQuality = DetailQuality::Medium;
    world_renderer::VegetationLodSettings vegetation;

    // How many particles breaking blocks throw up, and whether leaves drift
    // down from trees (and from how far).
    ParticleQuality particleQuality = ParticleQuality::Low;

    // Screen display settings.
    // The display's name; empty for the primary one.
    std::string monitor;
    ScreenMode screenMode = ScreenMode::Windowed;
    int width = 1280;
    int height = 720;

    bool vsync = true;

    // What draws the game. Both are read at startup.
    render::GraphicsApi graphicsApi = render::GraphicsApi::Auto;
    render::GpuId gpu{};

    // Threads for background work (world generation and meshing); 0 picks a
    // number for this machine. Read at startup, edited in settings.json.
    int workerThreads = 0;

    // Geometry detail of tree leaves: Texture (low) is a textured ball, Mesh
    // (high) is individual leaves.
    world_renderer::LeafStyle leafStyle = world_renderer::LeafStyle::Texture;

    // Camera clip planes (near and far).
    float nearClip = 0.1F;
    float farClip = 10000.0F;

    KeyBindings keys;

    // Debug: false draws and streams every chunk in range, ignoring the view
    // direction. Not saved.
    bool frustumCulling = true;
    // Debug: false draws what nearer terrain hides too. Not saved.
    bool occlusionCulling = true;
    // Debug: true keeps culling by what was hidden when it was turned on. Not
    // saved.
    bool freezeOcclusion = false;
    // Debug: false draws the faces of a chunk that point away from the camera
    // too. Not saved.
    bool faceCulling = true;

    // Debug: true flies a free camera through the world instead of walking.
    // Not saved.
    bool flyMode = false;

    void setLodQuality(DetailQuality quality)
    {
        lodQuality = quality;
        lod = lodPreset(quality);
    }

    void setVegetationQuality(DetailQuality quality)
    {
        vegetationQuality = quality;
        vegetation = vegetationPreset(quality);
    }

    // Resolutions `display` supports, largest first, without duplicates for
    // different refresh rates.
    [[nodiscard]] static std::vector<std::pair<int, int>>
    supportedResolutions(SDL_DisplayID display);

    // The names of the connected displays.
    [[nodiscard]] static std::vector<std::string> monitorNames();
    // The connected display named `monitor`, else the primary one.
    [[nodiscard]] SDL_DisplayID displayId() const;

    // Reads settings.json from the platform's per-user data directory (SDL's
    // pref path); missing or unreadable values keep their defaults.
    static Settings load();
    // Writes them back to the same file; logs and carries on if it fails.
    void save() const;
};

} // namespace ekrixi

#endif // EKRIXI_SETTINGS_SETTINGS_HPP
