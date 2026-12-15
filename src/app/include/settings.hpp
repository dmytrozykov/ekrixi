#ifndef EKRIXI_SETTINGS_HPP
#define EKRIXI_SETTINGS_HPP

#include <cstdint>
#include <utility>
#include <vector>

#include "controls/key_bindings.hpp"
#include "world/tree_crown.hpp"

namespace ekrixi
{

enum class ScreenMode : std::uint8_t
{
    Windowed,
    FullscreenWindowed,
    Fullscreen,
};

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

    // Columns around the viewer that are loaded and drawn, in chunks.
    int renderDistance = 8;

    // How far from the player, in blocks, leaves drift down from trees; 0
    // turns them off.
    static constexpr int kMaxLeafParticleDistance = 96;
    int leafParticleDistance = 32;

    // Screen display settings.
    ScreenMode screenMode = ScreenMode::Windowed;
    int width = 1280;
    int height = 720;

    bool vsync = true;

    // How tree leaves are drawn: a textured ball, or individual leaves.
    world::LeafStyle leafStyle = world::LeafStyle::Texture;

    // Camera clip planes (near and far).
    float nearClip = 0.1F;
    float farClip = 10000.0F;

    controls::KeyBindings keys;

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

#endif // EKRIXI_SETTINGS_HPP
