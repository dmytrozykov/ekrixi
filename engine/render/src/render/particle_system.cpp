#include "render/particle_system.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include <bx/math.h>

namespace ekrixi::render
{

namespace
{

using core::F32;

// A long frame is simulated as if it were this long, so a hitch cannot make a
// particle tunnel through the ground.
constexpr F32 kMaxFrame = 0.05F;
constexpr F32 kGravity = -20.0F;
// Share of the speed kept (and turned round) by a hit, and of the sideways
// motion and spin kept by landing.
constexpr F32 kRestitution = 0.35F;
constexpr F32 kFriction = 0.7F;
// Slower than this, a landing particle just rests.
constexpr F32 kRestSpeed = 1.0F;

// Moves a particle by its velocity, bouncing off solid ground. One axis at a
// time, so a hit on one still lets it slide on the others.
void collide(std::array<F32, 3>& position, std::array<F32, 3>& velocity,
             F32& spinSpeed, F32 reach, F32 dt,
             const ParticleSystem::SolidQuery& solid)
{
    for (std::size_t axis = 0; axis < 3; ++axis)
    {
        const F32 v = velocity.at(axis);
        if (v == 0.0F)
        {
            continue;
        }
        std::array<F32, 3> probe = position;
        probe.at(axis) += (v * dt) + (v > 0.0F ? reach : -reach);
        if (!solid(probe.at(0), probe.at(1), probe.at(2)))
        {
            position.at(axis) += v * dt;
            continue;
        }
        velocity.at(axis) = -v * kRestitution;
        if (axis == 1)
        {
            velocity.at(0) *= kFriction;
            velocity.at(2) *= kFriction;
            spinSpeed *= kFriction;
            if (std::abs(velocity.at(1)) < kRestSpeed)
            {
                velocity.at(1) = 0.0F;
            }
        }
    }
}

} // namespace

void ParticleSystem::spawn(const Spawn& spawn)
{
    if (m_particles.size() >= kMaxParticles)
    {
        m_particles.erase(m_particles.begin());
    }
    const bx::Vec3 axis{spawn.spinAxis.at(0), spawn.spinAxis.at(1),
                        spawn.spinAxis.at(2)};
    const bx::Vec3 unit =
        bx::length(axis) > 0.0F ? bx::normalize(axis) : bx::Vec3{0, 1, 0};
    m_particles.push_back({.position = spawn.position,
                           .velocity = spawn.velocity,
                           .spinAxis = {unit.x, unit.y, unit.z},
                           .spinSpeed = spawn.spinSpeed,
                           .angle = 0.0F,
                           .size = spawn.size,
                           .age = 0.0F,
                           .life = spawn.life,
                           .mesh = spawn.mesh,
                           .gravity = spawn.gravity,
                           .drag = spawn.drag,
                           .flutter = spawn.flutter});
}

void ParticleSystem::step(F32 dt, const SolidQuery& solid)
{
    dt = std::min(dt, kMaxFrame);

    for (std::size_t i = m_particles.size(); i-- > 0;)
    {
        Particle& p = m_particles.at(i);
        p.age += dt;
        if (p.age >= p.life)
        {
            m_particles.erase(m_particles.begin() +
                              static_cast<std::ptrdiff_t>(i));
            continue;
        }

        p.velocity.at(1) += kGravity * p.gravity * dt;
        if (p.flutter != 0.0F)
        {
            // Sways on its own beat: the spin speed tells particles apart.
            p.velocity.at(0) +=
                p.flutter * std::sin((p.age * 4.0F) + p.spinSpeed) * dt;
            p.velocity.at(2) +=
                p.flutter * std::cos((p.age * 3.3F) + (p.spinSpeed * 1.7F)) *
                dt;
        }
        if (p.drag > 0.0F)
        {
            const F32 keep = std::exp(-p.drag * dt);
            for (F32& component : p.velocity)
            {
                component *= keep;
            }
        }
        p.angle += p.spinSpeed * dt;
        collide(p.position, p.velocity, p.spinSpeed, p.size * 0.5F, dt, solid);
    }
}

void ParticleSystem::draw(Renderer& renderer, std::span<const Mesh> meshes,
                          const Material& material) const
{
    for (const Particle& p : m_particles)
    {
        if (p.mesh >= meshes.size())
        {
            continue;
        }
        std::array<F32, 16> rot{};
        bx::mtxFromQuaternion(
            rot.data(),
            bx::fromAxisAngle(
                bx::Vec3{p.spinAxis.at(0), p.spinAxis.at(1), p.spinAxis.at(2)},
                p.angle));
        Mat4 model = Mat4::identity();
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                model.m.at((row * 4) + col) = rot.at((row * 4) + col) * p.size;
            }
            model.m.at(12 + row) = p.position.at(row);
        }
        renderer.drawMesh(meshes.subspan(p.mesh, 1).front(), material, model);
    }
}

} // namespace ekrixi::render
