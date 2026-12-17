#ifndef EKRIXI_UI_MENU_HPP
#define EKRIXI_UI_MENU_HPP

#include <cstdint>
#include <string>
#include <vector>

#include <RmlUi/Core.h>
#include <SDL3/SDL.h>

#include "render/renderer.hpp"
#include "settings/settings.hpp"
#include "ui/commands.hpp"
#include "ui/rml_system.hpp"
#include "world/world_setup.hpp"

namespace ekrixi::ui
{

// The main menu, the pause menu and the settings screen they share, as RmlUi
// documents from assets/ui. A menu only reads the settings and the world setup;
// what the player chooses is pushed to a CommandQueue for Game to apply.
//
// Rml is global state: there can be only one Menu, and it must be shut down
// (shutdown() or the destructor) before the Renderer is destroyed.
class Menu
{
public:
    enum class Screen : std::uint8_t
    {
        None,
        Main,
        Pause,
        Settings,
        NewWorld, // pick a generator and seed before Play
    };

    Menu() = default;
    ~Menu();

    Menu(const Menu&) = delete;
    Menu& operator=(const Menu&) = delete;
    Menu(Menu&&) = delete;
    Menu& operator=(Menu&&) = delete;

    // `settings`, `setup` and `commands` must outlive the menu. Returns false
    // (and logs why) if the UI can't be set up.
    bool init(SDL_Window* window, render::Renderer& renderer,
              const Settings& settings, const world::WorldSetup& setup,
              CommandQueue& commands);

    // Releases everything RmlUi holds; safe to call twice.
    void shutdown();

    // Shows the main menu, the pause menu or (None) nothing. Opening the
    // settings screen is up to the buttons.
    void show(Screen screen);

    [[nodiscard]] Screen screen() const { return m_screen; }

    [[nodiscard]] bool visible() const { return m_screen != Screen::None; }

    // Leaves the settings screen for the menu that opened it and saves the
    // settings, or leaves the new world screen for the main menu. Does nothing
    // on the other screens.
    void back();

    // True while the controls tab waits for the key to bind. Game must then
    // hand key presses to processEvent() and treat them as nothing else (not
    // even Escape, which cancels the wait).
    [[nodiscard]] bool capturingKey() const { return m_rebinding >= 0; }

    // Feeds a window event to the menu. True if a document used it.
    bool processEvent(const SDL_Event& event);

    // Call when the window's size in pixels or its display scale changed.
    void resize();

    // Updates and draws the visible screen. Call between
    // Renderer::beginFrame() and endFrame(), after the world.
    void render(render::Renderer& renderer);

private:
    bool bindData(Rml::Context& context);
    // Opens one document and hides the others.
    void showDocument(Rml::ElementDocument* document);
    void openSettings();
    void openNewWorld();
    // Asks for a world with the seed in the seed field (empty: random, digits:
    // that number, anything else: a hash of the text).
    void createWorld();
    // Fills the settings screen's lists from what the machine has now.
    void updateChoices();
    // What the chosen monitor supports plus the current resolution.
    void updateResolutions();
    // Fills m_keyNames from the settings and the key being rebound.
    void updateKeyNames();

    SDL_Window* m_window = nullptr;
    const Settings* m_settings = nullptr;
    const world::WorldSetup* m_setup = nullptr;
    CommandQueue* m_commands = nullptr;
    std::string m_seedText;
    // Settings screen tab: 0 display, 1 graphics, 2 controls.
    int m_tab = 0;
    // The key action waiting for a key, or -1.
    int m_rebinding = -1;
    std::vector<std::string> m_keyLabels;
    std::vector<std::string> m_keyNames;
    // The settings as the settings screen last showed them.
    Settings m_seen;
    RmlSystem m_system;
    RmlFiles m_files;
    Rml::Context* m_context = nullptr;
    Rml::DataModelHandle m_model;
    Rml::ElementDocument* m_main = nullptr;
    Rml::ElementDocument* m_pause = nullptr;
    Rml::ElementDocument* m_settingsDocument = nullptr;
    Rml::ElementDocument* m_newWorld = nullptr;
    bool m_initialized = false;

    Screen m_screen = Screen::None;
    // The screen the settings were opened from.
    Screen m_settingsFrom = Screen::Main;
    // What the renderer was started with, to tell when a restart is due.
    render::GraphicsApi m_launchApi{};
    render::GpuId m_launchGpu;
    // Adapters the renderer can choose between.
    int m_gpuCount = 0;
    // Settings were reset; show them once Game has applied it.
    bool m_resetPending = false;
    // Whether the settings screen is drawn over a frozen game (pause menu)
    // rather than the bare main menu.
    bool m_paused = false;
};

} // namespace ekrixi::ui

#endif // EKRIXI_UI_MENU_HPP
