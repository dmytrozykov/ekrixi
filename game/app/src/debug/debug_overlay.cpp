#include "debug/debug_overlay.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <optional>
#include <random>
#include <span>
#include <string>

#ifdef __linux__
#include <unistd.h>
#endif

#include <SDL3/SDL.h>
#include <bx/math.h>
#include <imgui.h>

#include "jobs/job_system.hpp"
#include "render/render.hpp"
#include "settings/settings.hpp"
#include "world/world.hpp"
#include "world/world_setup.hpp"
#include "world_renderer/chunk_renderer.hpp"
#include "world_renderer/terrain_lod_renderer.hpp"

using ekrixi::ScreenMode;

namespace ekrixi::debug
{

namespace
{

constexpr float kMargin = 8.0F;
constexpr core::F64 kSmoothing = 0.05;
constexpr float kMinStreamBudgetMs = 0.5F;
constexpr float kMaxStreamBudgetMs = 10.0F;

constexpr float kBarWidth = 240.0F;
constexpr float kBarHeight = 14.0F;
constexpr float kKeySize = 10.0F;

constexpr ImU32 rgb(core::U32 r, core::U32 g, core::U32 b)
{
    return (0xffU << 24U) | (b << 16U) | (g << 8U) | r;
}

constexpr ImU32 kBarBackground = rgb(60, 60, 60);
constexpr ImU32 kBudgetLine = rgb(230, 230, 230);
constexpr ImU32 kOverBudget = rgb(230, 60, 60);

// One stretch of the frame in the budget bar.
struct Segment
{
    const char* label;
    core::F64 ms;
    ImU32 color;
};

const char* loadStateName(world::WorldLoadState state)
{
    switch (state)
    {
    case world::WorldLoadState::NotStarted:
        return "not started";
    case world::WorldLoadState::Initializing:
        return "initializing";
    case world::WorldLoadState::Ready:
        return "ready";
    case world::WorldLoadState::ShuttingDown:
        return "shutting down";
    case world::WorldLoadState::Stopped:
        return "stopped";
    }
    return "unknown";
}

// A bar of the segments laid end to end, with a line at the budget. The bar
// spans the budget, or the whole frame when that is longer.
void budgetBar(std::span<const Segment> segments, core::F64 budgetMs)
{
    core::F64 usedMs = 0.0;
    for (const Segment& segment : segments)
    {
        usedMs += std::max(segment.ms, 0.0);
    }
    const auto pxPerMs =
        static_cast<float>(kBarWidth / std::max({budgetMs, usedMs, 1e-3}));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    draw->AddRectFilled(origin, {origin.x + kBarWidth, origin.y + kBarHeight},
                        kBarBackground);

    float x = origin.x;
    for (const Segment& segment : segments)
    {
        const float width =
            static_cast<float>(std::max(segment.ms, 0.0)) * pxPerMs;
        draw->AddRectFilled({x, origin.y}, {x + width, origin.y + kBarHeight},
                            segment.color);
        x += width;
    }

    const float limit = origin.x + (static_cast<float>(budgetMs) * pxPerMs);
    draw->AddLine({limit, origin.y - 2.0F},
                  {limit, origin.y + kBarHeight + 2.0F},
                  usedMs > budgetMs ? kOverBudget : kBudgetLine, 2.0F);
    ImGui::Dummy({kBarWidth, kBarHeight});
}

void legendEntry(const Segment& segment, core::F64 budgetMs)
{
    ImGui::ColorButton(
        segment.label, ImGui::ColorConvertU32ToFloat4(segment.color),
        ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder,
        {kKeySize, kKeySize});
    ImGui::SameLine();
    ImGui::Text("%-14s %6.2f ms %5.1f%%", segment.label, segment.ms,
                budgetMs > 0.0 ? 100.0 * segment.ms / budgetMs : 0.0);
}

// A slider for a floating point value.
void slider(const char* label, core::F64& value, core::F64 min, core::F64 max,
            const char* format = "%.1f")
{
    ImGui::SliderScalar(label, ImGuiDataType_Double, &value, &min, &max,
                        format);
}

void wavelength(const char* label, core::F64& value)
{
    slider(label, value, 8.0, 4000.0, "%.0f blocks");
}

void octaves(const char* label, int& value)
{
    ImGui::SliderInt(label, &value, 1, 8);
}

// Resident memory of this process in bytes; 0 where it can't be read.
core::U64 residentBytes()
{
#ifdef __linux__
    std::ifstream statm("/proc/self/statm");
    unsigned long long size = 0;
    unsigned long long resident = 0;
    if (!(statm >> size >> resident))
    {
        return 0;
    }
    return resident * static_cast<core::U64>(sysconf(_SC_PAGESIZE));
#else
    return 0;
#endif
}

// Seeds come from a per-process engine; rand() is not thread safe.
core::U64 randomSeed()
{
    static std::mt19937_64 engine{std::random_device{}()};
    return engine();
}

constexpr double kMiB = 1024.0 * 1024.0;

// A combo that picks a preset; true when the player picked one.
bool presetCombo(const char* label, DetailQuality& quality)
{
    constexpr std::array<const char*, 4> kNames = {"Low", "Medium", "High",
                                                   "Very High"};
    int picked = static_cast<int>(quality);
    if (!ImGui::Combo(label, &picked, kNames.data(),
                      static_cast<int>(kNames.size())))
    {
        return false;
    }
    quality = static_cast<DetailQuality>(picked);
    return true;
}

void lodSection(Settings& settings)
{
    if (!ImGui::CollapsingHeader("Level of detail"))
    {
        return;
    }
    DetailQuality quality = settings.lodQuality;
    if (presetCombo("Preset##lod", quality))
    {
        settings.setLodQuality(quality);
    }
    world_renderer::LodSettings& lod = settings.lod;
    ImGui::Checkbox("Terrain LOD", &lod.terrainLod);
    constexpr std::array<const char*, world_renderer::kMaxLodLevel> kEnds = {
        "Level 0 end", "Level 1 end", "Level 2 end", "Level 3 end"};
    // Level 0 is loaded two chunks wider than this, up to the old limit.
    int low = 1;
    for (std::size_t i = 0; i < lod.levelEnd.size(); ++i)
    {
        const int high = i == 0 ? Settings::kMaxFullDetailDistance - 2 : 128;
        ImGui::SliderInt(kEnds.at(i), &lod.levelEnd.at(i), 1, high,
                         "%d chunks");
        lod.levelEnd.at(i) = std::max(lod.levelEnd.at(i), low);
        low = lod.levelEnd.at(i) + 1;
    }
    ImGui::SliderFloat("Sparse leaves from", &lod.treeSparseDistance, 0.0F,
                       512.0F, "%.0f blocks");
    ImGui::SliderFloat("Textured trees from", &lod.treeTextureDistance, 0.0F,
                       512.0F, "%.0f blocks");
    ImGui::SliderFloat("Medium trees from", &lod.treeMediumDistance, 0.0F,
                       512.0F, "%.0f blocks");
    ImGui::SliderFloat("Simple trees from", &lod.treeSimpleDistance, 0.0F,
                       512.0F, "%.0f blocks");
    ImGui::SliderFloat("Tree sprites from", &lod.treeSpriteDistance, 0.0F,
                       1024.0F, "%.0f blocks");
    ImGui::SliderFloat("Simple items from", &lod.itemLowDistance, 0.0F, 128.0F,
                       "%.0f blocks");
    ImGui::SliderFloat("Items fade from", &lod.itemFadeStart, 0.0F, 256.0F,
                       "%.0f blocks");
    ImGui::SliderFloat("Items gone at", &lod.itemFadeEnd, 0.0F, 256.0F,
                       "%.0f blocks");
    lod.itemFadeEnd = std::max(lod.itemFadeEnd, lod.itemFadeStart);
}

void vegetationSection(Settings& settings)
{
    if (!ImGui::CollapsingHeader("Vegetation"))
    {
        return;
    }
    DetailQuality quality = settings.vegetationQuality;
    if (presetCombo("Preset##vegetation", quality))
    {
        settings.setVegetationQuality(quality);
    }
    world_renderer::VegetationLodSettings& grass = settings.vegetation;
    ImGui::SliderFloat("Simple grass from", &grass.lowDistance, 0.0F, 128.0F,
                       "%.0f blocks");
    ImGui::SliderFloat("Grass fades from", &grass.fadeStart, 0.0F, 256.0F,
                       "%.0f blocks");
    ImGui::SliderFloat("Grass gone at", &grass.fadeEnd, 0.0F, 256.0F,
                       "%.0f blocks");
    grass.fadeEnd = std::max(grass.fadeEnd, grass.fadeStart);
}

} // namespace

bool DebugOverlay::worldTab(world::WorldSetup& setup, bool hasWorld)
{
    using world::GeneratorKind;
    constexpr std::array<const char*, 2> kNames = {"Basic (hills and oceans)",
                                                   "Flat"};
    int kind = static_cast<int>(setup.kind);
    if (ImGui::Combo("Generator", &kind, kNames.data(),
                     static_cast<int>(kNames.size())))
    {
        setup.kind = static_cast<GeneratorKind>(kind);
    }

    if (setup.kind == GeneratorKind::Basic)
    {
        // Seeds are shown in decimal and can be any 64-bit number.
        ImGui::InputScalar("Seed", ImGuiDataType_U64, &setup.seed);
        ImGui::SameLine();
        if (ImGui::Button("Random"))
        {
            setup.seed = randomSeed();
        }

        world::BasicGeneratorParams& p = setup.basic;
        if (ImGui::CollapsingHeader("Terrain"))
        {
            ImGui::SliderInt("Sea level", &p.seaLevel, 1, 200);
            slider("Hill height", p.hillAmplitude, 0.0, 200.0);
            slider("Mountain height", p.mountainAmplitude, 0.0, 600.0);
            wavelength("Hill size", p.terrainWavelength);
            octaves("Hill detail", p.terrainOctaves);
        }
        if (ImGui::CollapsingHeader("Continents"))
        {
            slider("Elevation swing", p.continentScale, 0.0, 300.0);
            slider("Land bias", p.landBias, -60.0, 100.0);
            wavelength("Continent size", p.continentWavelength);
            wavelength("Roughness size", p.roughnessWavelength);
        }
        if (ImGui::CollapsingHeader("Erosion"))
        {
            slider("Depth", p.erosionDepth, 0.0, 60.0);
            slider("Dry erosion", p.minErosion, 0.0, 1.0, "%.2f");
            slider("Wet erosion", p.maxErosion, 0.0, 1.0, "%.2f");
            wavelength("Gully size", p.erosionWavelength);
            octaves("Gully detail", p.erosionOctaves);
            wavelength("Rain size", p.precipitationWavelength);
        }
        if (ImGui::CollapsingHeader("Overhangs"))
        {
            slider("On plains", p.minOverhang, 0.0, 10.0, "%.2f");
            slider("On mountains", p.maxOverhang, 0.0, 10.0, "%.2f");
        }
        if (ImGui::CollapsingHeader("Surface"))
        {
            slider("Dirt depth", p.dirtDepth, 0.0, 10.0);
            slider("Sand", p.sandThreshold, -1.0, 1.0, "%.2f");
            slider("Gravel", p.gravelThreshold, -1.0, 1.0, "%.2f");
        }
        if (ImGui::CollapsingHeader("Trees"))
        {
            slider("Tree chance", p.treeChance, 0.0, 1.0, "%.2f");
            ImGui::SliderInt("Min tree height", &p.treeMinHeight, 1, 20);
            ImGui::SliderInt("Max tree height", &p.treeMaxHeight, 1, 20);
            ImGui::SliderInt("Tree spacing", &p.treeCell, 3, 16);
        }
        if (ImGui::CollapsingHeader("Ground cover"))
        {
            slider("Pebble chance", p.pebbleChance, 0.0, 0.2, "%.3f");
            slider("Stick chance", p.stickChance, 0.0, 0.5, "%.3f");
            slider("Stick radius", p.stickRadius, 1.0, 7.0, "%.1f blocks");
            slider("Tall grass chance", p.grassChance, 0.0, 1.0, "%.2f");
        }
        if (ImGui::CollapsingHeader("Branches and leaves"))
        {
            world::TreeCrownParams& c = setup.crown;
            ImGui::SliderInt("Min branches", &c.minBranches, 0, 10);
            ImGui::SliderInt("Max branches", &c.maxBranches, 0, 10);
            ImGui::SliderInt("Twigs per branch", &c.maxChildren, 0, 4);
            slider("Branches start", c.branchStart, 0.0, 0.9, "%.2f");
            slider("Branch length", c.branchLength, 0.5, 5.0, "%.1f blocks");
            slider("Twig length", c.childRatio, 0.2, 1.0, "%.2f");
            slider("Steepest angle", c.downAngleMin, 0.0, 90.0, "%.0f deg");
            slider("Flattest angle", c.downAngleMax, 0.0, 90.0, "%.0f deg");
            slider("Upward bend", c.upwardCurve, 0.0, 1.0, "%.2f");
            slider("Leaf blob radius", c.blobRadius, 0.5, 3.0, "%.1f blocks");
        }
        if (ImGui::Button("Reset values"))
        {
            setup.basic = world::BasicGeneratorParams{};
            setup.crown = world::TreeCrownParams{};
        }
    }
    else
    {
        ImGui::SliderInt("Stone layer", &setup.flatStone, 0, 200, "%d blocks");
        ImGui::SliderInt("Dirt layer", &setup.flatDirt, 0, 20, "%d blocks");
    }

    ImGui::Separator();
    const bool generate = ImGui::Button(hasWorld ? "Regenerate" : "Generate");
    if (!hasWorld)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("No world yet");
    }
    return generate;
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
bool DebugOverlay::draw(render::Renderer& renderer,
                        const render::Camera& camera, world::World* world,
                        world_renderer::ChunkRenderer& chunks,
                        const world_renderer::TerrainLodStats& tiles,
                        const jobs::JobSystem& jobs, Settings& settings,
                        world::WorldSetup& setup, const FrameTimings& timings)
{
    bool generate = false;
    // Restart smoothing when vsync changes, as the frame rate jumps.
    if (renderer.vsync() != m_lastVsync)
    {
        m_lastVsync = renderer.vsync();
        m_cpuMs = 0.0;
    }
    const render::FrameStats stats = renderer.stats();
    const core::F64 frameMs = stats.cpuFrameMs;
    m_cpuMs =
        m_cpuMs == 0.0 ? frameMs : m_cpuMs + ((frameMs - m_cpuMs) * kSmoothing);

    // The world's share is split into its phases; what's left of it is the
    // scans and unloading. bgfx renders on this thread, and with vsync on its
    // frame time includes waiting for the display, which isn't work: it only
    // counts when vsync is off.
    const world::WorldStats ws =
        world != nullptr ? world->stats() : world::WorldStats{};
    const world_renderer::WorldRenderStats rs = chunks.stats();
    const std::array<Segment, 6> segments = {{
        {.label = "Update", .ms = timings.updateMs, .color = rgb(90, 140, 230)},
        {.label = "World: gen", .ms = ws.generateMs, .color = rgb(80, 190, 90)},
        {.label = "World: mesh", .ms = rs.meshMs, .color = rgb(230, 200, 60)},
        {.label = "World: other",
         .ms = std::max(timings.worldMs - ws.generateMs - rs.meshMs, 0.0),
         .color = rgb(140, 140, 140)},
        {.label = "Render",
         .ms = timings.renderMs,
         .color = rgb(170, 110, 220)},
        {.label = "bgfx submit",
         .ms = stats.cpuSubmitMs,
         .color = rgb(230, 140, 60)},
    }};
    const std::span<const Segment> used =
        renderer.vsync() ? std::span(segments).first(segments.size() - 1)
                         : std::span(segments);
    core::F64 usedMs = 0.0;
    for (const Segment& segment : used)
    {
        usedMs += segment.ms;
    }

    m_history.at(m_historyNext) = static_cast<float>(frameMs);
    m_usedHistory.at(m_historyNext) = static_cast<float>(usedMs);
    m_cpuHistory.at(m_historyNext) = static_cast<float>(stats.cpuSubmitMs);
    m_gpuHistory.at(m_historyNext) = static_cast<float>(stats.gpuMs);
    m_historyNext = (m_historyNext + 1) % kHistorySize;

    ImGui::SetNextWindowPos({kMargin, kMargin}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.6F);
    // The title bar's arrow (or a double click on it) collapses the window.
    constexpr ImGuiWindowFlags kFlags =
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoMove;
    if (!ImGui::Begin("Debug", nullptr, kFlags))
    {
        ImGui::End();
        return false;
    }

    const render::RendererInfo info = renderer.info();
    ImGui::Text("ekrixi v%s", EKRIXI_VERSION);
    ImGui::Text("API: %s", info.apiName);
    ImGui::Text("GPU: %s (device 0x%04x)", info.gpuVendor, info.deviceId);
    ImGui::Separator();

    if (!ImGui::BeginTabBar("##tabs"))
    {
        ImGui::End();
        return false;
    }
    if (ImGui::BeginTabItem("Stats"))
    {
        ImGui::Text("FPS: %.1f (%.2f ms)",
                    m_cpuMs > 0.0 ? 1000.0 / m_cpuMs : 0.0, m_cpuMs);
        // The oldest sample is at m_historyNext, so the graph scrolls left.
        ImGui::PlotLines("##frametime", m_history.data(),
                         static_cast<int>(kHistorySize),
                         static_cast<int>(m_historyNext), "frame time (ms)",
                         0.0F, 33.3F, {240.0F, 50.0F});
        ImGui::Text("CPU: %.2f ms", stats.cpuSubmitMs);
        ImGui::PlotLines("##cputime", m_cpuHistory.data(),
                         static_cast<int>(kHistorySize),
                         static_cast<int>(m_historyNext), "CPU (ms)", 0.0F,
                         33.3F, {240.0F, 50.0F});
        if (stats.gpuMs > 0.0)
        {
            ImGui::Text("GPU: %.2f ms", stats.gpuMs);
            ImGui::PlotLines("##gputime", m_gpuHistory.data(),
                             static_cast<int>(kHistorySize),
                             static_cast<int>(m_historyNext), "GPU (ms)", 0.0F,
                             33.3F, {240.0F, 50.0F});
        }
        else
        {
            ImGui::TextDisabled("GPU: n/a");
        }
        if (const core::U64 ram = residentBytes(); ram > 0)
        {
            ImGui::Text("RAM: %.0f MiB", static_cast<double>(ram) / kMiB);
        }
        else
        {
            ImGui::TextDisabled("RAM: n/a");
        }
        if (stats.gpuMemoryUsed > 0)
        {
            ImGui::Text("VRAM: %.0f / %.0f MiB",
                        static_cast<double>(stats.gpuMemoryUsed) / kMiB,
                        static_cast<double>(stats.gpuMemoryMax) / kMiB);
        }
        else
        {
            ImGui::TextDisabled("VRAM: n/a");
        }
        ImGui::Text("Textures: %.1f MiB, targets: %.1f MiB",
                    static_cast<double>(stats.textureMemory) / kMiB,
                    static_cast<double>(stats.renderTargetMemory) / kMiB);
        ImGui::Separator();

        ImGui::Text("Frame budget: %.2f ms (%.0f Hz)", timings.budgetMs,
                    timings.refreshHz);
        ImGui::Text("Used: %.2f ms (%.0f%%)", usedMs,
                    timings.budgetMs > 0.0 ? 100.0 * usedMs / timings.budgetMs
                                           : 0.0);
        budgetBar(used, timings.budgetMs);
        for (const Segment& segment : used)
        {
            legendEntry(segment, timings.budgetMs);
        }
        if (renderer.vsync())
        {
            ImGui::TextDisabled("bgfx + vsync wait %.2f ms", stats.cpuSubmitMs);
        }
        const auto budget = static_cast<float>(timings.budgetMs);
        const auto over = std::ranges::count_if(
            m_usedHistory, [budget](float ms) { return ms > budget; });
        ImGui::Text("Over budget: %d of last %d frames, worst %.2f ms",
                    static_cast<int>(over), static_cast<int>(kHistorySize),
                    static_cast<double>(std::ranges::max(m_usedHistory)));
        ImGui::Separator();

        bool wireframe = renderer.wireframe();
        if (ImGui::Checkbox("Wireframe [F]", &wireframe))
        {
            renderer.setWireframe(wireframe);
        }
        ImGui::Separator();

        ImGui::Checkbox("Fly camera", &settings.flyMode);
        ImGui::TextDisabled("Tab: release/capture the mouse");
        const bx::Vec3& pos = camera.position();
        ImGui::Text("Cam: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
        ImGui::Text("Yaw %.0f  Pitch %.0f", bx::toDeg(camera.yaw()),
                    bx::toDeg(camera.pitch()));

        const auto terrain =
            world != nullptr ? world->generator().probe(
                                   static_cast<core::I32>(std::floor(pos.x)),
                                   static_cast<core::I32>(std::floor(pos.z)))
                             : std::nullopt;
        if (terrain)
        {
            ImGui::Text("Terrain: height %.1f (base %.1f), rain %.2f, "
                        "erosion %.1f",
                        terrain->height, terrain->baseHeight,
                        terrain->precipitation, terrain->erosion);
        }

        ImGui::Text("World: %s", world != nullptr
                                     ? loadStateName(world->loadState())
                                     : "none");
        ImGui::Text("Chunk: (%d, %d, %d)", ws.center.x, ws.center.y,
                    ws.center.z);
        ImGui::Text("%zu chunks in %zu columns, %zu meshes (%zu drawn, "
                    "%zu occluded)",
                    ws.chunks, ws.columns, rs.meshes, rs.drawnMeshes,
                    rs.occludedMeshes);
        ImGui::Text("Pending: %d columns, %d meshes", ws.pendingColumns,
                    rs.pendingMeshes);
        ImGui::Text("This frame: %d columns, %d meshes", ws.generatedColumns,
                    rs.meshedChunks);
        ImGui::Text("In flight: %d columns, %d meshes", ws.columnsInFlight,
                    rs.meshesInFlight);
        ImGui::Text("Far tiles: %zu meshes (%zu drawn, %zu occluded), "
                    "%d pending, %d in flight, %d failed",
                    tiles.meshes, tiles.drawn, tiles.occluded, tiles.pending,
                    tiles.inFlight, tiles.failed);
        const jobs::CpuBudget& cpus = jobs.budget();
        ImGui::Text("Workers: %d (%d usable CPUs, %d reserved)", cpus.workers,
                    cpus.usable, cpus.reserved);
        ImGui::Text("Failed: %d columns, %d meshes (%llu jobs)",
                    ws.failedColumns, rs.failedMeshes,
                    static_cast<unsigned long long>(jobs.failedTotal()));
        if (world != nullptr)
        {
            auto streamBudget = static_cast<float>(chunks.streamBudgetMs());
            if (ImGui::SliderFloat("Stream budget", &streamBudget,
                                   kMinStreamBudgetMs, kMaxStreamBudgetMs,
                                   "%.1f ms"))
            {
                chunks.setStreamBudgetMs(streamBudget);
            }
        }
        else
        {
            ImGui::TextDisabled("No world: see the World tab");
        }
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("World"))
    {
        generate = worldTab(setup, world != nullptr);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Settings"))
    {
        constexpr std::array<const char*, 3> kQualities = {"Low", "Medium",
                                                           "High"};
        int particles = static_cast<int>(settings.particleQuality);
        if (ImGui::Combo("Particles", &particles, kQualities.data(),
                         static_cast<int>(kQualities.size())))
        {
            settings.particleQuality = static_cast<ParticleQuality>(particles);
        }
        ImGui::Checkbox("VSync [V]", &settings.vsync);
        constexpr std::array<const char*, 2> kLeafStyles = {"Low", "High"};
        int leafStyle = static_cast<int>(settings.leafStyle);
        if (ImGui::Combo("Geometry detail", &leafStyle, kLeafStyles.data(),
                         static_cast<int>(kLeafStyles.size())))
        {
            settings.leafStyle =
                static_cast<world_renderer::LeafStyle>(leafStyle);
        }
        lodSection(settings);
        vegetationSection(settings);

        ImGui::SeparatorText("Screen");
        constexpr std::array<const char*, 3> kScreenModes = {
            "Windowed", "Fullscreen Windowed", "Fullscreen"};
        int screenMode = static_cast<int>(settings.screenMode);
        if (ImGui::Combo("Mode##screen", &screenMode, kScreenModes.data(),
                         static_cast<int>(kScreenModes.size())))
        {
            settings.screenMode = static_cast<ScreenMode>(screenMode);
        }

        if (m_resolutions.empty())
        {
            m_resolutions =
                Settings::supportedResolutions(settings.displayId());
        }
        const std::string current = std::to_string(settings.width) + " x " +
                                    std::to_string(settings.height);
        ImGui::BeginDisabled(settings.screenMode ==
                             ScreenMode::FullscreenWindowed);
        if (ImGui::BeginCombo("Resolution", current.c_str()))
        {
            for (const auto& [w, h] : m_resolutions)
            {
                const bool selected =
                    w == settings.width && h == settings.height;
                const std::string label =
                    std::to_string(w) + " x " + std::to_string(h);
                if (ImGui::Selectable(label.c_str(), selected))
                {
                    settings.width = w;
                    settings.height = h;
                }
                if (selected)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        if (settings.screenMode == ScreenMode::FullscreenWindowed)
        {
            ImGui::TextDisabled("Uses the desktop resolution");
        }

        ImGui::SeparatorText("Debug");
        ImGui::SliderFloat("Near clip##camera", &settings.nearClip, 0.01F,
                           10.0F, "%.2f");
        ImGui::SliderFloat("Far clip##camera", &settings.farClip, 100.0F,
                           100000.0F, "%.0f");
        ImGui::Checkbox("Frustum culling", &settings.frustumCulling);
        const bool occlusionSupported =
            render::Renderer::supportsOcclusionCulling();
        ImGui::BeginDisabled(!occlusionSupported);
        ImGui::Checkbox("Occlusion culling", &settings.occlusionCulling);
        ImGui::BeginDisabled(!settings.occlusionCulling);
        ImGui::Checkbox("Freeze occlusion", &settings.freezeOcclusion);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        if (!occlusionSupported)
        {
            ImGui::TextDisabled("This device can't run occlusion culling");
        }
        ImGui::Checkbox("Face culling", &settings.faceCulling);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    ImGui::Separator();
    ImGui::TextDisabled("[RMB] look  WASD/QE move  Shift fast");
    ImGui::End();
    return generate;
}

} // namespace ekrixi::debug
