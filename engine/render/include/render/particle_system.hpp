#ifndef EKRIXI_RENDER_PARTICLE_SYSTEM_HPP
#define EKRIXI_RENDER_PARTICLE_SYSTEM_HPP

#include <array>
#include <cstddef>
#include <functional>
#include <span>
#include <vector>

#include "core/core.hpp"
#include "render/material.hpp"
#include "render/mesh.hpp"
#include "render/renderer.hpp"

namespace ekrixi::render
{

// Short-lived spinning pieces that fall under gravity and bounce off solid
// ground, such as the bits of a broken block. Cheap on purpose: no collision
// between particles, and the ground is only a yes/no question about a point.
//
// The simulation needs no window or GPU; only draw() does. Everything runs on
// the thread that calls it.
class ParticleSystem
{
public:
    // Beyond this the oldest particle goes first.
    static constexpr std::size_t kMaxParticles = 256;

    // Is the point (x, y, z), in world coordinates, inside something solid?
    using SolidQuery = std::function<bool(core::F32, core::F32, core::F32)>;

    struct Spawn
    {
        std::array<core::F32, 3> position{};
        // Blocks per second.
        std::array<core::F32, 3> velocity{};
        // Need not be normalised; a zero axis means Y.
        std::array<core::F32, 3> spinAxis{0.0F, 1.0F, 0.0F};
        // Radians per second.
        core::F32 spinSpeed = 0.0F;
        // Blocks across.
        core::F32 size = 1.0F;
        // Seconds.
        core::F32 life = 1.0F;
        // Index into the meshes given to draw().
        core::U32 mesh = 0;
        // Share of the usual gravity: a leaf is a fraction of it.
        core::F32 gravity = 1.0F;
        // Air resistance, per second: the speed shrinks by this share while
        // it lasts, so a light particle settles at a slow fall.
        core::F32 drag = 0.0F;
        // Blocks per second squared of sideways sway, back and forth.
        core::F32 flutter = 0.0F;
    };

    void spawn(const Spawn& spawn);

    // Moves everything on by `dt` seconds and removes particles that are too
    // old.
    void step(core::F32 dt, const SolidQuery& solid);

    // Submits every particle to the renderer's current frame. `meshes[i]` is
    // the shape of the particles spawned with mesh == i, unit-sized and
    // centred on the origin. Particles with an unknown mesh are skipped.
    void draw(Renderer& renderer, std::span<const Mesh> meshes,
              const Material& material) const;

    void clear() { m_particles.clear(); }

    [[nodiscard]] std::size_t size() const { return m_particles.size(); }

    // Where the `index`th particle (oldest first) is.
    [[nodiscard]] const std::array<core::F32, 3>&
    position(std::size_t index) const
    {
        return m_particles.at(index).position;
    }

private:
    struct Particle
    {
        std::array<core::F32, 3> position;
        std::array<core::F32, 3> velocity;
        std::array<core::F32, 3> spinAxis; // unit length
        core::F32 spinSpeed;
        core::F32 angle;
        core::F32 size;
        core::F32 age;
        core::F32 life;
        core::U32 mesh;
        core::F32 gravity;
        core::F32 drag;
        core::F32 flutter;
    };

    // Oldest first.
    std::vector<Particle> m_particles;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_PARTICLE_SYSTEM_HPP
