#ifndef EKRIXI_PLAYER_PLAYER_CONTROLLER_HPP
#define EKRIXI_PLAYER_PLAYER_CONTROLLER_HPP

#include <SDL3/SDL.h>

#include "controls/free_fly_controller.hpp"
#include "controls/input_state.hpp"
#include "controls/key_bindings.hpp"
#include "controls/walk_controller.hpp"
#include "core/core.hpp"
#include "gameplay/camera_bob.hpp"
#include "player/player.hpp"
#include "render/render.hpp"
#include "world/world.hpp"

namespace ekrixi::player
{

// Turns input into movement: walks the player or flies the camera, and holds
// the mouse for whichever is active.
class PlayerController
{
public:
    explicit PlayerController(SDL_Window* window);

    // Switches between walking and flying when the setting changed.
    void updateMode(bool flyMode, Player& player);
    // Flying: moves the camera directly.
    void fly(core::F32 dt, const controls::InputState& input,
             const controls::KeyBindings& keys);
    // Walking: turns the view and moves the player. False if there is no world
    // to move in.
    [[nodiscard]] bool walk(core::F32 dt, const controls::InputState& input,
                            const controls::KeyBindings& keys,
                            bool inventoryOpen, const world::World* world,
                            Player& player);
    // Puts the camera at the player's eyes.
    void placeCamera(const Player& player);
    // Sways the view with the player's steps.
    void sway(core::F32 dt, const Player& player);

    void resetBob() { m_bob = {}; }

    // The view of a player who has just appeared in a world.
    void spawn(const Player& player);
    // Lets go of the mouse.
    void pause();
    // Takes the mouse back, if walking.
    void resume();

    [[nodiscard]] bool flying() const { return m_flying; }

    [[nodiscard]] bool captured() const { return m_walk.captured(); }

    void setCaptured(bool captured) { m_walk.setCaptured(captured); }

    [[nodiscard]] const render::Camera& camera() const { return m_camera; }

    [[nodiscard]] render::Camera& camera() { return m_camera; }

private:
    // Walk before fly, so that fly lets go of the mouse first.
    controls::WalkController m_walk;
    controls::FreeFlyController m_fly;
    render::Camera m_camera;
    gameplay::CameraBob m_bob;
    bool m_flying = false; // the mode last applied; see updateMode()
};

} // namespace ekrixi::player

#endif // EKRIXI_PLAYER_PLAYER_CONTROLLER_HPP
