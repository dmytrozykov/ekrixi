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
    static constexpr int kMinRenderDistance = 2;
    static constexpr int kMaxRenderDistance = 16;
    static constexpr int kMinWindowSize = 320;
    static constexpr int kMaxWindowSize = 16384;
    static constexpr float kMinNearClip = 0.01F;
    static constexpr int kMaxWorkerThreads = 64;

    // Columns around the viewer that are loaded and drawn, in chunks.
    int renderDistance = 8;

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
    // Debug: false draws the faces of a chunk that point away from the camera
    // too. Not saved.
    bool faceCulling = true;

    // Debug: true flies a free camera through the world instead of walking.
    // Not saved.
    bool flyMode = false;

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
