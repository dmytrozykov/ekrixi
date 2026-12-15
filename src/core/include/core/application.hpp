#ifndef EKRIXI_CORE_APPLICATION_HPP
#define EKRIXI_CORE_APPLICATION_HPP

#include <memory>
#include <string>

#include <SDL3/SDL.h>

#include "controls/input_state.hpp"
#include "core/types.hpp"
#include "platform/window.hpp"

namespace ekrixi::core
{

// Base class for a windowed program. run() creates the window, then loops:
// poll events (feeding InputState), update, render, until quit() is called or
// the window is closed. Derive and override the hooks; the window outlives
// onShutdown(), so release GPU resources there, not in the destructor.
class Application
{
public:
    struct Config
    {
        std::string title = "ekrixi";
        int width = 1280;
        int height = 720;
    };

    explicit Application(Config config);
    virtual ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

    // Returns the process exit code.
    int run();

    // Ends the loop after the current frame.
    void quit() { m_running = false; }

protected:
    [[nodiscard]] SDL_Window* window() const { return m_window.handle(); }

    [[nodiscard]] const controls::InputState& input() const { return m_input; }

    // Return false to abort startup (after logging why); onShutdown() is not
    // called in that case.
    virtual bool onInit() = 0;

    // Called for every event, after InputState has seen it. Quit events are
    // handled by the base class.
    virtual void onEvent(const SDL_Event& event) { (void)event; }

    // `dt` is the frame time in seconds, clamped so a stall doesn't teleport
    // anything.
    virtual void onUpdate(F32 dt) = 0;
    virtual void onRender() = 0;

    virtual void onShutdown() {}

private:
    Config m_config;
    platform::Window m_window;
    controls::InputState m_input;
    bool m_running = false;
};

// Implemented by the executable: builds the program's Application.
std::unique_ptr<Application> createApplication();

// Called by each platform's entry point (main / WinMain).
int runApplication();

} // namespace ekrixi::core

#endif // EKRIXI_CORE_APPLICATION_HPP
