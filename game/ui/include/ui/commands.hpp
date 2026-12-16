#ifndef EKRIXI_UI_COMMANDS_HPP
#define EKRIXI_UI_COMMANDS_HPP

#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <SDL3/SDL.h>

#include "core/core.hpp"
#include "gameplay/crafting.hpp"
#include "settings/settings.hpp"
#include "world/world_setup.hpp"
#include "world_renderer/crown_packing.hpp"

// What the player asks for through the UI. Menu and Hud only read the game's
// state; Game applies these to it.
namespace ekrixi::ui
{

// Settings screen.
struct SetRenderDistance
{
    int chunks = 0;
};

struct SetParticleQuality
{
    ParticleQuality quality{};
};

struct SetLodQuality
{
    DetailQuality quality{};
};

struct SetVegetationQuality
{
    DetailQuality quality{};
};

struct SetVsync
{
    bool enabled = false;
};

struct SetLeafStyle
{
    world_renderer::LeafStyle style{};
};

struct SetScreenMode
{
    ScreenMode mode{};
};

struct SetResolution
{
    int width = 0;
    int height = 0;
};

struct SetMonitor
{
    std::string name;
};

struct SetGraphicsApi
{
    render::GraphicsApi api{};
};

struct SetGpu
{
    render::GpuId gpu;
};

struct ResetDisplay
{
};

struct RebindKey
{
    std::size_t action = 0;
    SDL_Scancode key{};
};

struct ResetKeys
{
};

struct ResetGraphics
{
};

struct SaveSettings
{
};

// New world screen.
struct SetGenerator
{
    world::GeneratorKind kind{};
};

struct CreateWorld
{
    core::U64 seed = 0;
};

// Pause and main menu.
struct Resume
{
};

struct LeaveWorld
{
};

struct Exit
{
};

// Inventory screen.
struct MoveStack
{
    std::size_t from = 0;
    std::size_t to = 0;
};

struct Craft
{
    gameplay::Recipe recipe;
};

using Command =
    std::variant<SetRenderDistance, SetParticleQuality, SetLodQuality,
                 SetVegetationQuality, SetVsync, SetLeafStyle, SetScreenMode,
                 SetResolution, SetMonitor, SetGraphicsApi, SetGpu,
                 ResetDisplay, RebindKey, ResetKeys, ResetGraphics,
                 SaveSettings, SetGenerator, CreateWorld, Resume, LeaveWorld,
                 Exit, MoveStack, Craft>;

// Commands in the order the player gave them.
class CommandQueue
{
public:
    void push(Command command) { m_commands.push_back(std::move(command)); }

    // Everything pushed since the last call.
    [[nodiscard]] std::vector<Command> take()
    {
        return std::exchange(m_commands, {});
    }

private:
    std::vector<Command> m_commands;
};

} // namespace ekrixi::ui

#endif // EKRIXI_UI_COMMANDS_HPP
