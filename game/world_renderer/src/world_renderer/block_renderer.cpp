#include "world_renderer/block_renderer.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <utility>

#include <SDL3/SDL.h>
#include <bx/math.h>

#include "core/file.hpp"
#include "world_renderer/debris_vertex.hpp"
#include "world_renderer/world_shaders.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

namespace
{

using core::F32;
using core::I32;

using Vec3 = std::array<F32, 3>;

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
        return x >= 0 && y >= 0 && std::cmp_less(x, width) &&
               std::cmp_less(y, height) &&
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
    const std::span bytes(static_cast<const core::U8*>(file.data.get()),
                          file.size);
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

bool BlockRenderer::init()
{
    const BlockRegistry& registry = *m_registry;
    m_crackShader = render::Shader::load(worldShaders(), "crack");
    if (!m_crackShader.valid())
    {
        return false;
    }

    const render::Texture& textures = m_resources->textures();
    m_cubeMaterial = render::Material(m_resources->chunkShader());
    m_cubeMaterial.setTexture("s_texColor", textures);
    m_cubeMaterial.setState({.cull = render::CullMode::Back});
    m_spriteMaterial = render::Material(m_resources->debrisShader());
    m_spriteMaterial.setTexture("s_texColor", textures);
    m_spriteMaterial.setState({.cull = render::CullMode::None});
    // Seen from outside only, over the block, so nothing hides the cracks but
    // the blocks in front of them.
    m_crackMaterial = render::Material(m_crackShader);
    m_crackMaterial.setTexture("s_texColor", textures);
    m_crackMaterial.setState({.cull = render::CullMode::Back,
                              .depthWrite = false,
                              .blend = render::BlendMode::Alpha});

    if (!buildSprites())
    {
        return false;
    }

    render::BufferPool& pool = m_resources->pool();
    m_crackCubes.clear();
    m_crackCubes.resize(kCrackStages);
    for (int stage = 0; stage < kCrackStages; ++stage)
    {
        std::vector<core::U32> words;
        for (const Face face : kAllFaces)
        {
            words.push_back(static_cast<core::U32>(face) << 25U);
            words.push_back(m_resources->crackLayer(stage));
        }
        if (!pool.upload(m_crackCubes.at(static_cast<std::size_t>(stage)),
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
        if (!pool.upload(m_cubes.at(index), cubeQuads(registry, id)))
        {
            SDL_Log("Failed to upload the cube of block %u",
                    static_cast<unsigned>(id));
            return false;
        }
    }
    return true;
}

void BlockRenderer::setWater(const WaterView& water)
{
    const render::Vec4 value = waterUniform(water);
    m_cubeMaterial.setVector("u_water", value);
    m_spriteMaterial.setVector("u_water", value);
}

bool BlockRenderer::buildSprites()
{
    const BlockRegistry& registry = *m_registry;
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

void BlockRenderer::drawCube(render::Renderer& renderer, BlockId block,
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
        renderer.drawMesh(sprite, m_spriteMaterial, model);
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
    renderer.drawPulled(m_cubes.at(block), kQuadLayout, m_cubeMaterial, model);
}

void BlockRenderer::drawCrack(render::Renderer& renderer, I32 x, I32 y, I32 z,
                              int stage) const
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

} // namespace ekrixi::world_renderer
