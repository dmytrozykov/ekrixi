#include "world_renderer/world_render_system.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

namespace ekrixi::world_renderer
{

namespace
{

using core::F32;
using core::I32;
using core::U32;
using core::U8;

// Must match the chunk shader: a quad record is kQuadWords words, and the
// shader makes 6 vertices out of it (12 edge ends in the wireframe view).
constexpr render::PullLayout kQuadLayout = {
    .wordsPerItem = kQuadWords, .triangleVertices = 6, .lineVertices = 12};

// Must match shaders/vs_hex.sc: 20 triangles per run (6 sides of 2, and 4 for
// each cap), or their 60 edges in the wireframe view.
constexpr render::PullLayout kHexLayout = {
    .wordsPerItem = kHexWords, .triangleVertices = 60, .lineVertices = 120};

// Must match shaders/vs_prop.sc: 12 triangles per prop, whatever its kind, or
// their 36 edges in the wireframe view.
constexpr render::PullLayout kPropLayout = {
    .wordsPerItem = kPropWords, .triangleVertices = 36, .lineVertices = 72};

// Must match shaders/vs_branch.sc (a prism like the hexagonal blocks) and
// shaders/vs_leaves.sc (72 triangles, or their 216 edges).
constexpr render::PullLayout kBranchLayout = {
    .wordsPerItem = kBranchWords, .triangleVertices = 60, .lineVertices = 120};
constexpr render::PullLayout kBlobLayout = {
    .wordsPerItem = kBlobWords, .triangleVertices = 216, .lineVertices = 432};
// shaders/vs_foliage.sc: the same records, as kFoliageLeaves hexagonal leaves
// of 4 triangles each, or their 12 edges.
constexpr render::PullLayout kFoliageLayout = {
    .wordsPerItem = kBlobWords,
    .triangleVertices = kFoliageLeaves * 12,
    .lineVertices = kFoliageLeaves * 24};

// The six faces of the unit cube at the origin, one block wide each, in the
// packed record format of chunk_mesher.hpp.
std::vector<core::U32> cubeQuads(const BlockRegistry& registry, BlockId block)
{
    std::vector<core::U32> words;
    for (const Face face : kAllFaces)
    {
        words.push_back(static_cast<core::U32>(face) << 25U);
        words.push_back(registry.faceLayer(block, face));
    }
    return words;
}

// ---- Debris ---------------------------------------------------------------

using Vec3 = std::array<F32, 3>;

struct DebrisVertex
{
    Vec3 position;
    Vec3 texCoord; // u, v, layer
    std::array<core::U8, 4> color;
};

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

render::VertexLayout debrisLayout()
{
    render::VertexLayout layout;
    layout.add(render::VertexAttribute::Position, 3, render::AttributeType::F32)
        .add(render::VertexAttribute::TexCoord0, 3, render::AttributeType::F32)
        .add(render::VertexAttribute::Color0, 4, render::AttributeType::U8,
             true);
    return layout;
}

// ---- Sprites --------------------------------------------------------------

// Width and height of the picture of `block`'s icon, and whether each pixel is
// mostly opaque, read from the first mip level of its .ktx (the files
// ekrixi_compile_textures writes: version 1, RGBA8, top row first). Empty if
// the file can't be read.
struct Picture
{
    std::size_t width = 0;
    std::size_t height = 0;
    std::vector<bool> opaque;

    [[nodiscard]] bool solid(std::ptrdiff_t x, std::ptrdiff_t y) const
    {
        return x >= 0 && y >= 0 && static_cast<std::size_t>(x) < width &&
               static_cast<std::size_t>(y) < height &&
               opaque.at((static_cast<std::size_t>(y) * width) +
                         static_cast<std::size_t>(x));
    }
};

Picture readPicture(const std::string& name)
{
    constexpr std::size_t kHeader = 64;
    const char* base = SDL_GetBasePath();
    const core::FileData file =
        core::readFile(std::string(base != nullptr ? base : "") +
                       "assets/textures/blocks/" + name + ".ktx");
    if (file.data == nullptr || file.size < kHeader + 4)
    {
        return {};
    }
    const auto* bytes = static_cast<const core::U8*>(file.data.get());
    const auto word = [bytes](std::size_t offset)
    {
        return static_cast<std::size_t>(bytes[offset]) |
               (static_cast<std::size_t>(bytes[offset + 1]) << 8U) |
               (static_cast<std::size_t>(bytes[offset + 2]) << 16U) |
               (static_cast<std::size_t>(bytes[offset + 3]) << 24U);
    };
    Picture picture;
    picture.width = word(36);
    picture.height = word(40);
    const std::size_t start = kHeader + word(60) + 4; // key/value data, size
    const std::size_t pixels = picture.width * picture.height;
    if (pixels == 0 || file.size < start + (pixels * 4))
    {
        return {};
    }
    picture.opaque.resize(pixels);
    for (std::size_t i = 0; i < pixels; ++i)
    {
        picture.opaque.at(i) = bytes[start + (i * 4) + 3] >= 128U;
    }
    return picture;
}

// The picture as a slab one unit wide and tall and kSpriteDepth deep, centred
// on the origin: a quad on each side of every opaque pixel, and a quad toward
// every neighbour that is clear. Each quad samples the middle of its own pixel,
// so the sides are that pixel's colour all the way through.
void extrude(const Picture& picture, F32 layer,
             std::vector<DebrisVertex>& vertices,
             std::vector<core::U32>& indices)
{
    constexpr F32 kSpriteDepth = 0.14F;
    const auto w = static_cast<F32>(picture.width);
    const auto h = static_cast<F32>(picture.height);
    const F32 half = kSpriteDepth * 0.5F;

    const auto quad =
        [&](const std::array<Vec3, 4>& corners, F32 shade, F32 u, F32 v)
    {
        const auto first = static_cast<core::U32>(vertices.size());
        const auto level = static_cast<core::U8>(shade * 255.0F);
        for (const Vec3& corner : corners)
        {
            vertices.push_back({.position = corner,
                                .texCoord = {u, v, layer},
                                .color = {level, level, level, 255}});
        }
        for (const core::U32 i : {0U, 1U, 2U, 0U, 2U, 3U})
        {
            indices.push_back(first + i);
        }
    };

    for (std::size_t py = 0; py < picture.height; ++py)
    {
        for (std::size_t px = 0; px < picture.width; ++px)
        {
            const auto x = static_cast<std::ptrdiff_t>(px);
            const auto y = static_cast<std::ptrdiff_t>(py);
            if (!picture.solid(x, y))
            {
                continue;
            }
            const F32 u = (static_cast<F32>(px) + 0.5F) / w;
            const F32 v = (static_cast<F32>(py) + 0.5F) / h;
            const F32 x0 = (static_cast<F32>(px) / w) - 0.5F;
            const F32 x1 = (static_cast<F32>(px + 1) / w) - 0.5F;
            const F32 y1 = 0.5F - (static_cast<F32>(py) / h);
            const F32 y0 = 0.5F - (static_cast<F32>(py + 1) / h);

            quad({{{x0, y0, half},
                   {x1, y0, half},
                   {x1, y1, half},
                   {x0, y1, half}}},
                 1.0F, u, v);
            quad({{{x0, y0, -half},
                   {x0, y1, -half},
                   {x1, y1, -half},
                   {x1, y0, -half}}},
                 0.75F, u, v);
            if (!picture.solid(x - 1, y))
            {
                quad({{{x0, y0, -half},
                       {x0, y0, half},
                       {x0, y1, half},
                       {x0, y1, -half}}},
                     0.8F, u, v);
            }
            if (!picture.solid(x + 1, y))
            {
                quad({{{x1, y0, half},
                       {x1, y0, -half},
                       {x1, y1, -half},
                       {x1, y1, half}}},
                     0.8F, u, v);
            }
            if (!picture.solid(x, y - 1))
            {
                quad({{{x0, y1, half},
                       {x1, y1, half},
                       {x1, y1, -half},
                       {x0, y1, -half}}},
                     0.95F, u, v);
            }
            if (!picture.solid(x, y + 1))
            {
                quad({{{x0, y0, -half},
                       {x1, y0, -half},
                       {x1, y0, half},
                       {x0, y0, half}}},
                     0.6F, u, v);
            }
        }
    }
}

} // namespace

bool WorldRenderSystem::init()
{
    const BlockRegistry& registry = *m_registry;
    if (!render::Renderer::supportsPulling())
    {
        SDL_Log("Chunk rendering needs vertex pulling (storage buffers and "
                "gl_VertexID in vertex shaders), which this device lacks");
        return false;
    }

    m_shader = render::Shader::load("chunk");
    if (!m_shader.valid())
    {
        return false;
    }

    // Layer 0 has no file: it is the "missing texture" checker.
    std::vector<std::string> paths{""};
    for (const std::string& name : registry.textureNames())
    {
        paths.push_back("assets/textures/blocks/" + name + ".ktx");
    }
    m_waterShader = render::Shader::load("water");
    if (!m_waterShader.valid())
    {
        return false;
    }

    m_hexShader = render::Shader::load("hex");
    if (!m_hexShader.valid())
    {
        return false;
    }

    m_propShader = render::Shader::load("prop");
    if (!m_propShader.valid())
    {
        return false;
    }

    m_branchShader = render::Shader::load("branch");
    m_leavesShader = render::Shader::load("leaves");
    m_leafCoreShader = render::Shader::load("leafcore");
    m_foliageShader = render::Shader::load("foliage");
    if (!m_branchShader.valid() || !m_leavesShader.valid() ||
        !m_leafCoreShader.valid() || !m_foliageShader.valid())
    {
        return false;
    }

    m_debrisShader = render::Shader::load("debris");
    if (!m_debrisShader.valid())
    {
        return false;
    }
    m_crackShader = render::Shader::load("crack");
    if (!m_crackShader.valid())
    {
        return false;
    }

    // The crack pictures follow the block textures in the array.
    for (int stage = 0; stage < kCrackStages; ++stage)
    {
        paths.push_back("assets/textures/blocks/crack_" +
                        std::to_string(stage) + ".ktx");
    }
    m_textures =
        render::Texture::loadArray(paths, render::TextureFilter::Point);
    if (!m_textures.valid())
    {
        return false;
    }

    m_material = render::Material(m_shader);
    m_material.setTexture("s_texColor", m_textures);
    m_material.setState({.cull = render::CullMode::Back});

    // The prisms are closed, so like the cubes they are seen from outside.
    m_hexMaterial = render::Material(m_hexShader);
    m_hexMaterial.setTexture("s_texColor", m_textures);
    m_hexMaterial.setState({.cull = render::CullMode::Back});

    // Props are thin and seen from both sides.
    m_propMaterial = render::Material(m_propShader);
    m_propMaterial.setTexture("s_texColor", m_textures);
    m_propMaterial.setState({.cull = render::CullMode::None});

    // Branches and leaves are closed too.
    m_branchMaterial = render::Material(m_branchShader);
    m_branchMaterial.setTexture("s_texColor", m_textures);
    m_branchMaterial.setState({.cull = render::CullMode::Back});
    m_leavesMaterial = render::Material(m_leavesShader);
    m_leavesMaterial.setTexture("s_texColor", m_textures);
    m_leavesMaterial.setState({.cull = render::CullMode::Back});
    m_leafCoreMaterial = render::Material(m_leafCoreShader);
    m_leafCoreMaterial.setTexture("s_texColor", m_textures);
    m_leafCoreMaterial.setState({.cull = render::CullMode::Back});
    // Single leaves are flat, and seen from both sides.
    m_foliageMaterial = render::Material(m_foliageShader);
    m_foliageMaterial.setTexture("s_texColor", m_textures);
    m_foliageMaterial.setState({.cull = render::CullMode::None});

    // Water is seen from both sides, and doesn't hide what is behind it from
    // the depth test.
    m_waterMaterial = render::Material(m_waterShader);
    m_waterMaterial.setTexture("s_texColor", m_textures);
    m_waterMaterial.setState({.cull = render::CullMode::None,
                              .depthWrite = false,
                              .blend = render::BlendMode::Alpha});
    // Seen from outside only, over the block, so nothing hides the cracks but
    // the blocks in front of them.
    m_crackMaterial = render::Material(m_crackShader);
    m_crackMaterial.setTexture("s_texColor", m_textures);
    m_crackMaterial.setState({.cull = render::CullMode::Back,
                              .depthWrite = false,
                              .blend = render::BlendMode::Alpha});
    m_debrisMaterial = render::Material(m_debrisShader);
    m_debrisMaterial.setTexture("s_texColor", m_textures);
    m_debrisMaterial.setState({.cull = render::CullMode::None});
    setWater({});

    if (!buildDebris(registry) || !buildSprites(registry))
    {
        return false;
    }

    m_crackCubes.clear();
    m_crackCubes.resize(kCrackStages);
    const auto firstCrackLayer =
        static_cast<core::U32>(registry.textureNames().size() + 1);
    for (int stage = 0; stage < kCrackStages; ++stage)
    {
        std::vector<core::U32> words;
        for (const Face face : kAllFaces)
        {
            words.push_back(static_cast<core::U32>(face) << 25U);
            words.push_back(firstCrackLayer + static_cast<core::U32>(stage));
        }
        if (!m_pool.upload(m_crackCubes.at(static_cast<std::size_t>(stage)),
                           words))
        {
            SDL_Log("Failed to upload the crack cube %d", stage);
            return false;
        }
    }

    m_cubes.clear();
    m_cubes.resize(registry.blockCount());

    for (std::size_t index = 1; index < registry.blockCount(); ++index)
    {
        const auto id = static_cast<BlockId>(index);
        if (!m_pool.upload(m_cubes.at(index), cubeQuads(registry, id)))
        {
            SDL_Log("Failed to upload the cube of block %u",
                    static_cast<unsigned>(id));
            return false;
        }
    }
    return true;
}

void WorldRenderSystem::setStreamBudgetMs(core::F64 ms)
{
    m_streamBudgetMs = std::max(ms, 0.0);
}

void WorldRenderSystem::update(World& world, const bx::Vec3& viewer,
                               const ColumnPriority& priority)
{
    const core::U64 start = SDL_GetPerformanceCounter();
    // Taking in columns comes out of the same budget.
    const core::F64 left =
        std::max(m_streamBudgetMs - world.stats().generateMs, 0.0);
    const core::U64 deadline =
        start +
        static_cast<core::U64>(
            left * static_cast<core::F64>(SDL_GetPerformanceFrequency()) /
            1000.0);

    const auto unloaded = [&world](const auto& entry)
    {
        return !world.columnLoaded(entry.first.x, entry.first.z);
    };
    std::erase_if(m_meshes, unloaded);
    std::erase_if(m_leafSpots, unloaded);
    m_queue.dropUnloaded(world);

    int uploaded = 0;
    m_queue.collect(
        deadline,
        [this, &uploaded](const ChunkPos& position, const ChunkMeshData& data)
        {
            upload(position, data);
            if (data.blobData.empty())
            {
                m_leafSpots.erase(position);
            }
            else
            {
                m_leafSpots[position] = leafSpots(data, position);
            }
            ++uploaded;
        });
    m_stats.meshMs = core::msSince(start);
    m_stats.meshedChunks = uploaded;

    m_queue.start(world, viewer, priority);
    m_stats.meshes = m_meshes.size();
    m_stats.workers = m_jobs->workers();
    m_stats.pendingMeshes = m_queue.pending();
    m_stats.meshesInFlight = static_cast<int>(m_queue.inFlight());
}

void WorldRenderSystem::setWater(const WaterView& water)
{
    const render::Vec4 value{.x = water.level,
                             .y = water.camera.x,
                             .z = water.camera.y,
                             .w = water.camera.z};
    m_material.setVector("u_water", value);
    m_waterMaterial.setVector("u_water", value);
    m_hexMaterial.setVector("u_water", value);
    m_propMaterial.setVector("u_water", value);
    m_branchMaterial.setVector("u_water", value);
    m_leavesMaterial.setVector("u_water", value);
    m_leafCoreMaterial.setVector("u_water", value);
    m_foliageMaterial.setVector("u_water", value);
    m_debrisMaterial.setVector("u_water", value);
}

void WorldRenderSystem::upload(const ChunkPos& position,
                               const ChunkMeshData& data)
{
    if (data.quadData.empty() && data.translucentQuadData.empty() &&
        data.hexData.empty() && data.propData.empty() &&
        data.branchData.empty() && data.blobData.empty())
    {
        m_meshes.erase(position);
        return;
    }

    if (!uploadMesh(m_meshes[position], data))
    {
        SDL_Log("Failed to upload the mesh of chunk (%d, %d, %d)",
                static_cast<int>(position.x), static_cast<int>(position.y),
                static_cast<int>(position.z));
        m_meshes.erase(position);
    }
}

bool WorldRenderSystem::uploadMesh(ChunkMesh& mesh, const ChunkMeshData& data)
{
    mesh.faceQuads = data.faceQuads;
    return m_pool.upload(mesh.opaque, data.quadData) &&
           m_pool.upload(mesh.translucent, data.translucentQuadData) &&
           m_pool.upload(mesh.hex, data.hexData) &&
           m_pool.upload(mesh.props, data.propData) &&
           m_pool.upload(mesh.branches, data.branchData) &&
           m_pool.upload(mesh.blobs, data.blobData);
}

void WorldRenderSystem::uploadTree(U32 id, const ChunkMeshData& data)
{
    if (!uploadMesh(m_trees[id], data))
    {
        SDL_Log("Failed to upload the mesh of tree %u", id);
        removeTree(id);
    }
}

void WorldRenderSystem::removeTree(U32 id)
{
    m_trees.erase(id);
}

void WorldRenderSystem::clearTrees()
{
    m_trees.clear();
}

void WorldRenderSystem::drawTree(render::Renderer& renderer, U32 id,
                                 const std::array<F32, 16>& model) const
{
    const auto found = m_trees.find(id);
    if (found == m_trees.end())
    {
        return;
    }
    const ChunkMesh& mesh = found->second;
    const render::Mat4 matrix{.m = model};
    renderer.drawPulled(mesh.hex, kHexLayout, m_hexMaterial, matrix);
    renderer.drawPulled(mesh.branches, kBranchLayout, m_branchMaterial, matrix);
    if (m_leafStyle == LeafStyle::Mesh)
    {
        renderer.drawPulled(mesh.blobs, kBlobLayout, m_leafCoreMaterial,
                            matrix);
        renderer.drawPulled(mesh.blobs, kFoliageLayout, m_foliageMaterial,
                            matrix);
    }
    else
    {
        renderer.drawPulled(mesh.blobs, kBlobLayout, m_leavesMaterial, matrix);
    }
}

void WorldRenderSystem::reset(const TreeCrownParams& crown)
{
    m_queue.reset(crown);
    m_meshes.clear();
    m_trees.clear();
    m_leafSpots.clear();
    m_stats = {};
}

std::size_t WorldRenderSystem::draw(render::Renderer& renderer,
                                    const render::Frustum& frustum,
                                    const bx::Vec3& viewer)
{
    struct Visible
    {
        const ChunkMesh* mesh;
        render::Mat4 model;
        F32 distance; // squared, from the viewer to the chunk's centre
        U8 seen;      // faces of the chunk the viewer can see, see Face
    };

    std::vector<Visible> visible;
    visible.reserve(m_meshes.size());

    for (const auto& [position, mesh] : m_meshes)
    {
        const bx::Vec3 min{static_cast<F32>(position.x * kChunkSize),
                           static_cast<F32>(position.y * kChunkSize),
                           static_cast<F32>(position.z * kChunkSize)};
        bx::Vec3 max{min.x + kChunkSize, min.y + kChunkSize,
                     min.z + kChunkSize};
        bx::Vec3 low = min;
        if (!mesh.branches.empty() || !mesh.blobs.empty())
        {
            // A crown reaches out of the chunk of the top of its trunk.
            low = {min.x - kCrownReachSide, min.y - kCrownReachSide,
                   min.z - kCrownReachSide};
            max = {max.x + kCrownReachSide, max.y + kCrownReachUp,
                   max.z + kCrownReachSide};
        }
        if (!frustum.intersectsBox(low, max))
        {
            continue;
        }
        const F32 half = kChunkSize * 0.5F;
        const F32 dx = min.x + half - viewer.x;
        const F32 dy = min.y + half - viewer.y;
        const F32 dz = min.z + half - viewer.z;
        visible.push_back(
            {&mesh, render::Mat4::translation(min.x, min.y, min.z),
             (dx * dx) + (dy * dy) + (dz * dz),
             facesSeenFrom(position, viewer.x, viewer.y, viewer.z)});
    }

    // Nearest first, so the depth test rejects what is behind. Drawing one
    // material at a time lets the renderer keep its bindings between chunks.
    std::ranges::sort(visible, [](const Visible& a, const Visible& b)
                      { return a.distance < b.distance; });

    const auto drawAll = [&](render::PooledBuffer ChunkMesh::* stream,
                             const render::PullLayout& layout,
                             const render::Material& material)
    {
        for (const Visible& chunk : visible)
        {
            renderer.drawPulled(chunk.mesh->*stream, layout, material,
                                chunk.model);
        }
    };

    for (const Visible& chunk : visible)
    {
        if (!m_faceCulling)
        {
            renderer.drawPulled(chunk.mesh->opaque, kQuadLayout, m_material,
                                chunk.model);
            continue;
        }
        const QuadRuns runs = faceRuns(chunk.mesh->faceQuads, chunk.seen);
        for (U32 i = 0; i < runs.size; ++i)
        {
            renderer.drawPulled(chunk.mesh->opaque, kQuadLayout, m_material,
                                chunk.model, runs.runs.at(i).first,
                                runs.runs.at(i).count);
        }
    }
    drawAll(&ChunkMesh::hex, kHexLayout, m_hexMaterial);
    drawAll(&ChunkMesh::props, kPropLayout, m_propMaterial);
    drawAll(&ChunkMesh::branches, kBranchLayout, m_branchMaterial);
    if (m_leafStyle == LeafStyle::Mesh)
    {
        drawAll(&ChunkMesh::blobs, kBlobLayout, m_leafCoreMaterial);
        drawAll(&ChunkMesh::blobs, kFoliageLayout, m_foliageMaterial);
    }
    else
    {
        drawAll(&ChunkMesh::blobs, kBlobLayout, m_leavesMaterial);
    }

    // Water blends over what is behind it, so farthest first.
    for (const Visible& chunk : std::views::reverse(visible))
    {
        renderer.drawPulled(chunk.mesh->translucent, kQuadLayout,
                            m_waterMaterial, chunk.model);
    }
    m_stats.drawnMeshes = visible.size();
    return visible.size();
}

void WorldRenderSystem::drawCrack(render::Renderer& renderer, I32 x, I32 y,
                                  I32 z, int stage) const
{
    if (stage < 0 || stage >= kCrackStages)
    {
        return;
    }
    // A hair bigger than the block, so the cracks lie just over its faces.
    constexpr F32 kGrow = 0.002F;
    const render::Mat4 model = render::Mat4{
        .m = {1.0F + (2 * kGrow), 0, 0, 0, 0, 1.0F + (2 * kGrow), 0, 0, 0, 0,
              1.0F + (2 * kGrow), 0, static_cast<F32>(x) - kGrow,
              static_cast<F32>(y) - kGrow, static_cast<F32>(z) - kGrow, 1}};
    renderer.drawPulled(m_crackCubes.at(static_cast<std::size_t>(stage)),
                        kQuadLayout, m_crackMaterial, model);
}

bool WorldRenderSystem::buildDebris(const BlockRegistry& registry)
{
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

bool WorldRenderSystem::buildSprites(const BlockRegistry& registry)
{
    const render::VertexLayout layout = debrisLayout();
    m_sprites.clear();
    m_sprites.resize(registry.blockCount());
    for (std::size_t index = 1; index < registry.blockCount(); ++index)
    {
        const auto id = static_cast<BlockId>(index);
        if (!registry.isSprite(id))
        {
            continue;
        }
        const core::U16 layer = registry.iconLayer(id);
        const Picture picture =
            layer == BlockRegistry::kMissingLayer
                ? Picture{}
                : readPicture(registry.textureNames().at(layer - 1U));
        std::vector<DebrisVertex> vertices;
        std::vector<core::U32> indices;
        extrude(picture, static_cast<F32>(layer), vertices, indices);
        if (!indices.empty() &&
            !m_sprites.at(index).upload(std::span<const DebrisVertex>(vertices),
                                        layout, indices))
        {
            SDL_Log("Failed to upload the sprite of block %zu", index);
            return false;
        }
    }
    return true;
}

core::U32 WorldRenderSystem::debrisMesh(BlockId block, core::U8 shape)
{
    constexpr auto kShapes = static_cast<core::U32>(kDebrisShapes);
    return (static_cast<core::U32>(block) * kShapes) + (shape % kShapes);
}

void WorldRenderSystem::drawCube(render::Renderer& renderer, BlockId block,
                                 const std::array<F32, 3>& position,
                                 const std::array<F32, 4>& rotation,
                                 F32 scale) const
{
    if (block == kAir || block >= m_cubes.size())
    {
        return;
    }
    // A sprite is drawn about its middle already.
    std::array<F32, 16> rot{};
    bx::mtxFromQuaternion(rot.data(),
                          bx::Quaternion{rotation.at(0), rotation.at(1),
                                         rotation.at(2), rotation.at(3)});
    render::Mat4 model = render::Mat4::identity();
    const render::Mesh& sprite = m_sprites.at(block);
    if (!sprite.empty())
    {
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                model.m.at((row * 4) + col) = rot.at((row * 4) + col) * scale;
            }
            model.m.at(12 + row) = position.at(row);
        }
        renderer.drawMesh(sprite, m_debrisMaterial, model);
        return;
    }

    // The cube's corner is its origin, so shift it by half its size after
    // turning it, to turn about the middle.
    for (std::size_t row = 0; row < 3; ++row)
    {
        F32 centre = 0.0F;
        for (std::size_t col = 0; col < 3; ++col)
        {
            model.m.at((row * 4) + col) = rot.at((row * 4) + col) * scale;
            centre += rot.at((col * 4) + row);
        }
        model.m.at(12 + row) = position.at(row) - (0.5F * scale * centre);
    }
    renderer.drawPulled(m_cubes.at(block), kQuadLayout, m_material, model);
}

} // namespace ekrixi::world_renderer
