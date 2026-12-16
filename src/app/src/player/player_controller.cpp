#include "player/player_controller.hpp"

#include <cmath>

#include <bx/math.h>

namespace ekrixi::player
{

using core::F32;

PlayerController::PlayerController(SDL_Window* window)
    : m_walk(window), m_fly(window)
{
}

void PlayerController::updateMode(bool flyMode, Player& player)
{
    if (flyMode == m_flying)
    {
        return;
    }
    m_flying = flyMode;
    if (m_flying)
    {
        m_walk.setCaptured(
            false); // flying looks while the right button is held
        return;
    }
    // Land where the camera is: its eyes are the player's eyes.
    const bx::Vec3 eye = m_camera.position();
    player.setPosition({eye.x, eye.y - player.eyeHeight(), eye.z});
    m_fly.release();
    m_walk.setCaptured(true);
}

void PlayerController::fly(F32 dt, const controls::InputState& input,
                           const controls::KeyBindings& keys)
{
    const controls::FlyMotion motion = m_fly.update(input, keys, dt);
    m_camera.rotate(motion.yaw, motion.pitch);

    const bx::Vec3 forward = m_camera.forward();
    const bx::Vec3 right = m_camera.right();
    const bx::Vec3 wish(
        (forward.x * motion.forward) + (right.x * motion.right),
        (forward.y * motion.forward) + (right.y * motion.right) + motion.up,
        (forward.z * motion.forward) + (right.z * motion.right));
    if (bx::length(wish) >= 1e-4F)
    {
        m_camera.translate(bx::mul(bx::normalize(wish), motion.distance));
    }
}

bool PlayerController::walk(F32 dt, const controls::InputState& input,
                            const controls::KeyBindings& keys,
                            bool inventoryOpen, const world::World* world,
                            Player& player)
{
    const controls::WalkMotion motion = m_walk.update(input, keys);
    if (inventoryOpen && m_walk.captured())
    {
        m_walk.setCaptured(false); // Tab must not take the cursor back
    }
    m_camera.rotate(motion.yaw, motion.pitch);
    if (world == nullptr)
    {
        return false;
    }

    player.update(dt, motion, m_camera.yaw(),
                  [world](core::I32 x, core::I32 y, core::I32 z)
                  { return world->isSolid(x, y, z); });
    return true;
}

void PlayerController::placeCamera(const Player& player)
{
    const auto& feet = player.position();
    m_camera.setPosition({static_cast<F32>(feet[0]),
                          static_cast<F32>(feet[1] + player.eyeHeight()),
                          static_cast<F32>(feet[2])});
}

void PlayerController::sway(F32 dt, const Player& player)
{
    const auto& vel = player.velocity();
    const auto bob = m_bob.update(
        dt, static_cast<F32>(std::hypot(vel[0], vel[2])), player.onGround());
    m_camera.translate(bx::add(bx::mul(m_camera.right(), bob.right),
                               bx::Vec3{0.0F, bob.up, 0.0F}));
}

void PlayerController::spawn(const Player& player)
{
    // Start above the surface, looking slightly down, and drop in.
    m_camera = render::Camera();
    placeCamera(player);
    m_camera.rotate(0.0F, -0.3F);
    resume();
}

void PlayerController::pause()
{
    // A fly-look in progress holds the mouse too.
    m_fly.release();
    m_walk.setCaptured(false);
}

void PlayerController::resume()
{
    if (!m_flying)
    {
        m_walk.setCaptured(true);
    }
}

} // namespace ekrixi::player
