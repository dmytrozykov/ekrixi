#include "world_renderer/particle_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <span>

#include <SDL3/SDL.h>
#include <bx/math.h>

#include "world_renderer/debris_vertex.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

namespace
{

using core::F32;

using Vec3 = std::array<F32, 3>;

struct Shape
{
    std::vector<Vec3> points;
    std::vector<std::array<std::size_t, 3>> triangles;
};

// Random lumps around the origin, a block wide at most; nothing about them
// is meant to look like a real fragment. `kind` picks box, tetrahedron,
// wedge or pyramid.
Shape makeShape(std::size_t kind, std::mt19937& random)
{
    const auto jitter = [&random](F32 amount)
    {
        return std::uniform_real_distribution<F32>(-amount, amount)(random);
    };
    Shape shape;
    switch (kind % 4)
    {
    case 0: // box with wobbly corners
    {
        for (std::size_t i = 0; i < 8; ++i)
        {
            shape.points.push_back(
                {(((i & 1U) != 0U) ? 0.5F : -0.5F) + jitter(0.2F),
                 (((i & 2U) != 0U) ? 0.5F : -0.5F) + jitter(0.2F),
                 (((i & 4U) != 0U) ? 0.5F : -0.5F) + jitter(0.2F)});
        }
        constexpr std::array<std::array<std::size_t, 4>, 6> kQuads = {
            {{0, 1, 3, 2},
             {4, 5, 7, 6},
             {0, 1, 5, 4},
             {2, 3, 7, 6},
             {0, 2, 6, 4},
             {1, 3, 7, 5}}};
        for (const auto& q : kQuads)
        {
            shape.triangles.push_back({q.at(0), q.at(1), q.at(2)});
            shape.triangles.push_back({q.at(0), q.at(2), q.at(3)});
        }
        break;
    }
    case 1: // tetrahedron
        for (const Vec3& corner : std::array<Vec3, 4>{
                 {{1, 1, 1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}}})
        {
            shape.points.push_back({(corner.at(0) * 0.45F) + jitter(0.15F),
                                    (corner.at(1) * 0.45F) + jitter(0.15F),
                                    (corner.at(2) * 0.45F) + jitter(0.15F)});
        }
        shape.triangles = {{0, 1, 2}, {0, 1, 3}, {0, 2, 3}, {1, 2, 3}};
        break;
    case 2: // wedge: a triangle pulled up into a prism
    {
        const std::array<Vec3, 3> base = {
            {{-0.5F, 0.0F, -0.4F}, {0.5F, 0.0F, -0.3F}, {0.0F, 0.0F, 0.5F}}};
        const F32 half = 0.25F + std::abs(jitter(0.2F));
        for (const F32 y : {-half, half})
        {
            for (const Vec3& p : base)
            {
                shape.points.push_back(
                    {p.at(0) + jitter(0.12F), y, p.at(2) + jitter(0.12F)});
            }
        }
        shape.triangles = {{0, 1, 2}, {3, 4, 5}, {0, 1, 4}, {0, 4, 3},
                           {1, 2, 5}, {1, 5, 4}, {2, 0, 3}, {2, 3, 5}};
        break;
    }
    default: // pyramid
        shape.points = {{-0.5F + jitter(0.1F), -0.4F, -0.5F + jitter(0.1F)},
                        {0.5F + jitter(0.1F), -0.4F, -0.5F + jitter(0.1F)},
                        {0.5F + jitter(0.1F), -0.4F, 0.5F + jitter(0.1F)},
                        {-0.5F + jitter(0.1F), -0.4F, 0.5F + jitter(0.1F)},
                        {jitter(0.2F), 0.5F, jitter(0.2F)}};
        shape.triangles = {{0, 1, 4}, {1, 2, 4}, {2, 3, 4},
                           {3, 0, 4}, {0, 1, 2}, {0, 2, 3}};
        break;
    }
    // Every piece is a bit different in length, width and height.
    const Vec3 stretch = {
        std::uniform_real_distribution<F32>(0.6F, 1.2F)(random),
        std::uniform_real_distribution<F32>(0.6F, 1.2F)(random),
        std::uniform_real_distribution<F32>(0.6F, 1.2F)(random)};
    for (Vec3& p : shape.points)
    {
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            p.at(axis) *= stretch.at(axis);
        }
    }
    return shape;
}

// Flat-shaded vertices of `shape`, textured with a small square patch (a
// quarter of the picture across) of `layer`, laid on every face by dropping
// the axis that face looks along. Faces are lit from above.
std::vector<DebrisVertex> debrisVertices(const Shape& shape, F32 layer,
                                         F32 patchU, F32 patchV)
{
    constexpr F32 kPatch = 0.25F;
    Vec3 centre{};
    for (const Vec3& p : shape.points)
    {
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            centre.at(axis) +=
                p.at(axis) / static_cast<F32>(shape.points.size());
        }
    }

    std::vector<DebrisVertex> vertices;
    for (const auto& tri : shape.triangles)
    {
        const std::array<Vec3, 3> corner = {shape.points.at(tri.at(0)),
                                            shape.points.at(tri.at(1)),
                                            shape.points.at(tri.at(2))};
        const bx::Vec3 a{corner.at(1).at(0) - corner.at(0).at(0),
                         corner.at(1).at(1) - corner.at(0).at(1),
                         corner.at(1).at(2) - corner.at(0).at(2)};
        const bx::Vec3 b{corner.at(2).at(0) - corner.at(0).at(0),
                         corner.at(2).at(1) - corner.at(0).at(1),
                         corner.at(2).at(2) - corner.at(0).at(2)};
        bx::Vec3 normal = bx::normalize(bx::cross(a, b));
        const bx::Vec3 outward{
            ((corner.at(0).at(0) + corner.at(1).at(0) + corner.at(2).at(0)) /
             3.0F) -
                centre.at(0),
            ((corner.at(0).at(1) + corner.at(1).at(1) + corner.at(2).at(1)) /
             3.0F) -
                centre.at(1),
            ((corner.at(0).at(2) + corner.at(1).at(2) + corner.at(2).at(2)) /
             3.0F) -
                centre.at(2)};
        if (bx::dot(normal, outward) < 0.0F)
        {
            normal = bx::neg(normal);
        }

        const F32 light = std::max(
            0.0F, bx::dot(normal, bx::normalize(bx::Vec3{0.3F, 0.9F, 0.4F})));
        const auto shade =
            static_cast<core::U8>((0.5F + (0.5F * light)) * 255.0F);

        // The two axes left once the one the face looks along is dropped.
        const F32 ax = std::abs(normal.x);
        const F32 ay = std::abs(normal.y);
        const F32 az = std::abs(normal.z);
        const std::size_t first = (ax >= ay && ax >= az) ? 1 : 0;
        const std::size_t second = (az >= ax && az >= ay) ? 1 : 2;
        for (const Vec3& p : corner)
        {
            const F32 u = std::clamp(p.at(first) + 0.5F, 0.0F, 1.0F);
            const F32 v = std::clamp(p.at(second) + 0.5F, 0.0F, 1.0F);
            vertices.push_back({.position = p,
                                .texCoord = {patchU + (u * kPatch),
                                             patchV + (v * kPatch), layer},
                                .color = {shade, shade, shade, 255}});
        }
    }
    return vertices;
}

} // namespace

bool ParticleRenderer::init()
{
    m_material = render::Material(m_resources->debrisShader());
    m_material.setTexture("s_texColor", m_resources->textures());
    m_material.setState({.cull = render::CullMode::None});
    return buildDebris();
}

void ParticleRenderer::setWater(const WaterView& water)
{
    m_material.setVector("u_water", waterUniform(water));
}

bool ParticleRenderer::buildDebris()
{
    const BlockRegistry& registry = *m_registry;
    const render::VertexLayout layout = debrisLayout();

    // Always the same pieces, so every run looks alike.
    std::mt19937 random(12345U);
    m_debris.clear();
    m_debris.resize(registry.blockCount() * kDebrisShapes);
    for (std::size_t block = 1; block < registry.blockCount(); ++block)
    {
        for (std::size_t shape = 0; shape < kDebrisShapes; ++shape)
        {
            // A patch of any face of the block, so a grass block also breaks
            // into green and brown bits.
            const Face face = kAllFaces.at(random() % kAllFaces.size());
            const auto layer = static_cast<F32>(
                registry.faceLayer(static_cast<BlockId>(block), face));
            const F32 patchU =
                std::uniform_real_distribution<F32>(0.0F, 0.75F)(random);
            const F32 patchV =
                std::uniform_real_distribution<F32>(0.0F, 0.75F)(random);
            const std::vector<DebrisVertex> vertices =
                debrisVertices(makeShape(shape, random), layer, patchU, patchV);
            std::vector<core::U32> indices(vertices.size());
            for (std::size_t i = 0; i < indices.size(); ++i)
            {
                indices.at(i) = static_cast<core::U32>(i);
            }
            if (!m_debris.at((block * kDebrisShapes) + shape)
                     .upload(std::span<const DebrisVertex>(vertices), layout,
                             indices))
            {
                SDL_Log("Failed to upload debris of block %zu", block);
                return false;
            }
        }
    }
    return true;
}

core::U32 ParticleRenderer::debrisMesh(BlockId block, core::U8 shape)
{
    constexpr auto kShapes = static_cast<core::U32>(kDebrisShapes);
    return (static_cast<core::U32>(block) * kShapes) + (shape % kShapes);
}

} // namespace ekrixi::world_renderer
