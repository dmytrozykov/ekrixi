#ifndef EKRIXI_SETTINGS_SETTINGS_HPP
#define EKRIXI_SETTINGS_SETTINGS_HPP

#include <cstdint>
#include <utility>
#include <vector>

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
    ScreenMode screenMode = ScreenMode::Windowed;
    int width = 1280;
    int height = 720;

    bool vsync = true;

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

    // Resolutions the primary display supports, largest first, without
    // duplicates for different refresh rates.
    [[nodiscard]] static std::vector<std::pair<int, int>>
    supportedResolutions();

    // Reads settings.json from the platform's per-user data directory (SDL's
    // pref path); missing or unreadable values keep their defaults.
    static Settings load();
    // Writes them back to the same file; logs and carries on if it fails.
    void save() const;
};

} // namespace ekrixi

#endif // EKRIXI_SETTINGS_SETTINGS_HPP
