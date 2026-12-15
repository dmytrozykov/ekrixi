#ifndef EKRIXI_SETTINGS_HPP
#define EKRIXI_SETTINGS_HPP

#include <cstdint>

namespace ekrixi
{

enum class ScreenMode : std::uint8_t
{
    Windowed,
    FullscreenWindowed,
    Fullscreen,
};

// Player-facing options. Owned by Game, which applies them each frame; for now
// the debug overlay's Settings tab is the only thing that edits them.
struct Settings
{
    static constexpr int kMinRenderDistance = 2;
    static constexpr int kMaxRenderDistance = 16;
    static constexpr int kMinWindowSize = 320;
    static constexpr int kMaxWindowSize = 16384;
    static constexpr float kMinNearClip = 0.01F;

    // Columns around the viewer that are loaded and drawn, in chunks.
    int renderDistance = 8;

    // Screen display settings.
    ScreenMode screenMode = ScreenMode::Windowed;
    int width = 1280;
    int height = 720;

    bool vsync = true;

    // Camera clip planes (near and far).
    float nearClip = 0.1F;
    float farClip = 10000.0F;

    // Debug: false draws and streams every chunk in range, ignoring the view
    // direction. Not saved.
    bool frustumCulling = true;

    // Debug: true flies a free camera through the world instead of walking.
    // Not saved.
    bool flyMode = false;

    // Reads settings.json from the platform's per-user data directory (SDL's
    // pref path); missing or unreadable values keep their defaults.
    static Settings load();
    // Writes them back to the same file; logs and carries on if it fails.
    void save() const;
};

} // namespace ekrixi

#endif // EKRIXI_SETTINGS_HPP
