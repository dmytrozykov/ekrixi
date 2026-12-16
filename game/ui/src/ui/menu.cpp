#include "ui/menu.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <string>
#include <utility>

#include "render/rml_renderer.hpp"

namespace ekrixi::ui
{

namespace
{

constexpr const char* kFontRegular = "assets/ui/fonts/NotoSans-Regular.ttf";
constexpr const char* kFontBold = "assets/ui/fonts/NotoSans-Bold.ttf";

std::string resolutionLabel(int width, int height)
{
    return std::to_string(width) + " x " + std::to_string(height);
}

std::string gpuValue(render::GpuId gpu)
{
    std::array<char, 10> text{};
    std::snprintf(text.data(), text.size(), "%04x:%04x", gpu.vendorId,
                  gpu.deviceId);
    return text.data();
}

std::string gpuLabel(render::GpuId gpu)
{
    if (gpu == render::GpuId{})
    {
        return "Default";
    }
    std::array<char, 5> device{};
    std::snprintf(device.data(), device.size(), "%04x", gpu.deviceId);
    return std::string(render::gpuVendorName(gpu.vendorId)) + " (" +
           device.data() + ")";
}

// Replaces the options of the select `id` with (value, label) pairs. Options
// are added from code: ones made by data-for in a <select> get no click
// handler, so choosing one did nothing.
void fillSelect(Rml::ElementDocument& document, const char* id,
                const std::vector<std::pair<std::string, std::string>>& options)
{
    auto* select = rmlui_dynamic_cast<Rml::ElementFormControlSelect*>(
        document.GetElementById(id));
    if (select == nullptr)
    {
        return;
    }
    select->RemoveAll();
    for (const auto& [value, label] : options)
    {
        select->Add(Rml::StringUtilities::EncodeRml(label), value);
    }
}

// Seeds come from a per-process engine; rand() is not thread safe.
core::U64 randomSeed()
{
    static std::mt19937_64 engine{std::random_device{}()};
    return engine();
}

// Whether a setting the settings screen shows differs.
bool changed(const Settings& a, const Settings& b)
{
    return a.renderDistance != b.renderDistance || a.vsync != b.vsync ||
           a.screenMode != b.screenMode || a.width != b.width ||
           a.height != b.height || a.leafStyle != b.leafStyle ||
           a.particleQuality != b.particleQuality ||
           a.lodQuality != b.lodQuality ||
           a.vegetationQuality != b.vegetationQuality ||
           a.monitor != b.monitor || a.graphicsApi != b.graphicsApi ||
           a.gpu != b.gpu || a.keys.keys != b.keys.keys;
}

} // namespace

Menu::~Menu()
{
    shutdown();
}

bool Menu::init(SDL_Window* window, render::Renderer& renderer,
                const Settings& settings, const world::WorldSetup& setup,
                CommandQueue& commands)
{
    m_window = window;
    m_settings = &settings;
    m_setup = &setup;
    m_commands = &commands;
    m_launchApi = settings.graphicsApi;
    m_launchGpu = settings.gpu;

    Rml::SetSystemInterface(&m_system);
    Rml::SetFileInterface(&m_files);
    if (!Rml::Initialise())
    {
        SDL_Log("Failed to initialise RmlUi");
        return false;
    }
    m_initialized = true;

    if (!Rml::LoadFontFace(kFontRegular) || !Rml::LoadFontFace(kFontBold))
    {
        SDL_Log("Failed to load the menu fonts from assets/ui/fonts");
        return false;
    }

    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    m_context = Rml::CreateContext("menu", Rml::Vector2i(width, height),
                                   &renderer.uiRenderer());
    if (m_context == nullptr)
    {
        SDL_Log("Failed to create the menu context");
        return false;
    }
    m_context->SetDensityIndependentPixelRatio(
        std::max(SDL_GetWindowDisplayScale(window), 1.0F));

    if (!bindData(*m_context))
    {
        return false;
    }

    m_main = m_context->LoadDocument("assets/ui/main_menu.rml");
    m_pause = m_context->LoadDocument("assets/ui/pause_menu.rml");
    m_settingsDocument = m_context->LoadDocument("assets/ui/settings.rml");
    m_newWorld = m_context->LoadDocument("assets/ui/new_world.rml");
    if (m_main == nullptr || m_pause == nullptr ||
        m_settingsDocument == nullptr || m_newWorld == nullptr)
    {
        SDL_Log("Failed to load the menu documents from assets/ui");
        return false;
    }
    if (Rml::Element* version = m_main->GetElementById("version"))
    {
        version->SetInnerRML("v" EKRIXI_VERSION);
    }
    return true;
}

void Menu::shutdown()
{
    if (!m_initialized)
    {
        return;
    }
    // Documents and the context go with the library; they use the render
    // interface, which the caller destroys after this.
    Rml::Shutdown();
    m_initialized = false;
    m_context = nullptr;
    m_main = nullptr;
    m_pause = nullptr;
    m_settingsDocument = nullptr;
    m_newWorld = nullptr;
    m_screen = Screen::None;
}

bool Menu::bindData(Rml::Context& context)
{
    Rml::DataModelConstructor model = context.CreateDataModel("menu");
    if (!model)
    {
        SDL_Log("Failed to create the menu data model");
        return false;
    }

    const Settings* settings = m_settings;
    CommandQueue* commands = m_commands;
    model.BindFunc(
        "render_distance",
        [settings](Rml::Variant& value) { value = settings->renderDistance; },
        [commands](const Rml::Variant& value)
        {
            commands->push(SetRenderDistance{
                std::clamp(value.Get<int>(), Settings::kMinRenderDistance,
                           Settings::kMaxRenderDistance)});
        });
    model.BindFunc(
        "particle_quality", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->particleQuality); },
        [commands](const Rml::Variant& value)
        {
            const int quality = std::clamp(
                value.Get<int>(), 0, static_cast<int>(ParticleQuality::High));
            commands->push(
                SetParticleQuality{static_cast<ParticleQuality>(quality)});
        });
    model.BindFunc(
        "lod_quality", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->lodQuality); },
        [commands](const Rml::Variant& value)
        {
            const int quality = std::clamp(
                value.Get<int>(), 0, static_cast<int>(DetailQuality::VeryHigh));
            commands->push(SetLodQuality{static_cast<DetailQuality>(quality)});
        });
    model.BindFunc(
        "vegetation_quality", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->vegetationQuality); },
        [commands](const Rml::Variant& value)
        {
            const int quality = std::clamp(
                value.Get<int>(), 0, static_cast<int>(DetailQuality::VeryHigh));
            commands->push(
                SetVegetationQuality{static_cast<DetailQuality>(quality)});
        });
    model.BindFunc(
        "vsync", [settings](Rml::Variant& value) { value = settings->vsync; },
        [commands](const Rml::Variant& value)
        { commands->push(SetVsync{value.Get<bool>()}); });
    model.BindFunc(
        "leaf_style", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->leafStyle); },
        [commands](const Rml::Variant& value)
        {
            const int style =
                std::clamp(value.Get<int>(), 0,
                           static_cast<int>(world_renderer::LeafStyle::Mesh));
            commands->push(
                SetLeafStyle{static_cast<world_renderer::LeafStyle>(style)});
        });
    model.BindFunc(
        "screen_mode", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->screenMode); },
        [commands](const Rml::Variant& value)
        {
            const int mode = std::clamp(
                value.Get<int>(), 0, static_cast<int>(ScreenMode::Fullscreen));
            commands->push(SetScreenMode{static_cast<ScreenMode>(mode)});
        });
    model.BindFunc(
        "resolution", [settings](Rml::Variant& value)
        { value = resolutionLabel(settings->width, settings->height); },
        [commands](const Rml::Variant& value)
        {
            int width = 0;
            int height = 0;
            if (std::sscanf(value.Get<Rml::String>().c_str(), "%d x %d", &width,
                            &height) == 2)
            {
                commands->push(SetResolution{
                    .width = std::clamp(width, Settings::kMinWindowSize,
                                        Settings::kMaxWindowSize),
                    .height = std::clamp(height, Settings::kMinWindowSize,
                                         Settings::kMaxWindowSize)});
            }
        });
    // Removing a list's selected option reports an empty value, which the
    // setters below ignore.
    model.BindFunc(
        "monitor",
        [settings](Rml::Variant& value)
        {
            // The one in use when the saved one isn't connected.
            const char* name = SDL_GetDisplayName(settings->displayId());
            value = Rml::String(name != nullptr ? name : "");
        },
        [commands](const Rml::Variant& value)
        {
            auto name = value.Get<Rml::String>();
            if (!name.empty())
            {
                commands->push(SetMonitor{std::move(name)});
            }
        });
    model.BindFunc(
        "graphics_api",
        [settings](Rml::Variant& value)
        {
            const auto apis = render::Renderer::supportedApis();
            const bool supported =
                std::ranges::find(apis, settings->graphicsApi) != apis.end();
            value = static_cast<int>(supported ? settings->graphicsApi
                                               : render::GraphicsApi::Auto);
        },
        [commands](const Rml::Variant& value)
        {
            if (value.Get<Rml::String>().empty())
            {
                return;
            }
            const int api =
                std::clamp(value.Get<int>(), 0,
                           static_cast<int>(render::GraphicsApi::Metal));
            commands->push(
                SetGraphicsApi{static_cast<render::GraphicsApi>(api)});
        });
    model.BindFunc(
        "gpu",
        [settings](Rml::Variant& value) { value = gpuValue(settings->gpu); },
        [commands](const Rml::Variant& value)
        {
            render::GpuId gpu;
            if (std::sscanf(value.Get<Rml::String>().c_str(), "%4hx:%4hx",
                            &gpu.vendorId, &gpu.deviceId) == 2)
            {
                commands->push(SetGpu{gpu});
            }
        });
    model.Bind("gpu_count", &m_gpuCount);
    model.BindFunc("restart_needed",
                   [this](Rml::Variant& value)
                   {
                       value = m_settings->graphicsApi != m_launchApi ||
                               m_settings->gpu != m_launchGpu;
                   });
    const world::WorldSetup* setup = m_setup;
    model.BindFunc(
        "generator",
        [setup](Rml::Variant& value) { value = static_cast<int>(setup->kind); },
        [commands](const Rml::Variant& value)
        {
            const int kind =
                std::clamp(value.Get<int>(), 0,
                           static_cast<int>(world::GeneratorKind::Flat));
            commands->push(
                SetGenerator{static_cast<world::GeneratorKind>(kind)});
        });
    model.Bind("seed", &m_seedText);
    model.RegisterArray<std::vector<std::string>>();
    model.Bind("tab", &m_tab);
    model.Bind("key_labels", &m_keyLabels);
    model.Bind("key_names", &m_keyNames);
    m_keyLabels.assign(kKeyActionLabels.begin(), kKeyActionLabels.end());
    updateKeyNames();
    model.BindEventCallback("set_tab",
                            [this](Rml::DataModelHandle handle, Rml::Event&,
                                   const Rml::VariantList& args)
                            {
                                m_tab = args.empty() ? 0 : args[0].Get<int>();
                                m_rebinding = -1;
                                updateKeyNames();
                                handle.DirtyVariable("tab");
                            });
    model.BindEventCallback(
        "rebind",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
        {
            const int index = args.empty() ? -1 : args[0].Get<int>();
            m_rebinding = index >= 0 && std::cmp_less(index, kKeyActionCount)
                              ? index
                              : -1;
            updateKeyNames();
        });
    model.BindEventCallback(
        "reset_keys",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            m_commands->push(ResetKeys{});
            m_rebinding = -1;
            updateKeyNames();
        });
    model.BindEventCallback(
        "reset_display",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            m_commands->push(ResetDisplay{});
            m_resetPending = true;
        });
    model.BindEventCallback(
        "reset_graphics",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            m_commands->push(ResetGraphics{});
            m_resetPending = true;
        });
    model.Bind("paused", &m_paused);

    const auto send = [commands](const Command& command)
    {
        return [commands, command](Rml::DataModelHandle, Rml::Event&,
                                   const Rml::VariantList&)
        {
            commands->push(command);
        };
    };
    model.BindEventCallback("resume", send(Resume{}));
    model.BindEventCallback("main_menu", send(LeaveWorld{}));
    model.BindEventCallback("exit", send(Exit{}));
    model.BindEventCallback(
        "open_settings", [this](Rml::DataModelHandle, Rml::Event&,
                                const Rml::VariantList&) { openSettings(); });
    model.BindEventCallback(
        "new_world", [this](Rml::DataModelHandle, Rml::Event&,
                            const Rml::VariantList&) { openNewWorld(); });
    model.BindEventCallback("create",
                            [this](Rml::DataModelHandle, Rml::Event&,
                                   const Rml::VariantList&) { createWorld(); });
    model.BindEventCallback("random_seed",
                            [this](Rml::DataModelHandle handle, Rml::Event&,
                                   const Rml::VariantList&)
                            {
                                m_seedText = std::to_string(randomSeed());
                                handle.DirtyVariable("seed");
                            });
    model.BindEventCallback("back",
                            [this](Rml::DataModelHandle, Rml::Event&,
                                   const Rml::VariantList&) { back(); });

    m_model = model.GetModelHandle();
    return true;
}

void Menu::showDocument(Rml::ElementDocument* document)
{
    for (Rml::ElementDocument* other :
         {m_main, m_pause, m_settingsDocument, m_newWorld})
    {
        if (other != nullptr && other != document)
        {
            other->Hide();
        }
    }
    if (document != nullptr)
    {
        document->Show();
    }
}

void Menu::show(Screen screen)
{
    if (!m_initialized)
    {
        return;
    }
    m_screen = screen;
    switch (screen)
    {
    case Screen::Main:
        m_paused = false;
        showDocument(m_main);
        break;
    case Screen::Pause:
        m_paused = true;
        showDocument(m_pause);
        break;
    case Screen::Settings:
        showDocument(m_settingsDocument);
        break;
    case Screen::NewWorld:
        showDocument(m_newWorld);
        break;
    case Screen::None:
        showDocument(nullptr);
        break;
    }
    m_model.DirtyAllVariables();
}

void Menu::openSettings()
{
    m_settingsFrom = m_screen == Screen::Pause ? Screen::Pause : Screen::Main;
    updateChoices();
    m_seen = *m_settings;
    m_tab = 0;
    m_rebinding = -1;
    updateKeyNames();
    show(Screen::Settings);
}

void Menu::openNewWorld()
{
    m_seedText = std::to_string(m_setup->seed);
    show(Screen::NewWorld);
}

void Menu::createWorld()
{
    core::U64 seed = 0;
    if (m_seedText.empty())
    {
        seed = randomSeed();
    }
    else if (m_seedText.find_first_not_of("0123456789") == std::string::npos &&
             m_seedText.size() < 20)
    {
        seed = std::strtoull(m_seedText.c_str(), nullptr, 10);
    }
    else
    {
        seed = std::hash<std::string>{}(m_seedText);
    }
    m_commands->push(CreateWorld{seed});
}

void Menu::back()
{
    if (m_screen == Screen::NewWorld)
    {
        show(Screen::Main);
        return;
    }
    if (m_screen != Screen::Settings)
    {
        return;
    }
    m_rebinding = -1;
    m_commands->push(SaveSettings{});
    show(m_settingsFrom);
}

void Menu::updateChoices()
{
    std::vector<std::pair<std::string, std::string>> options;
    for (const std::string& name : Settings::monitorNames())
    {
        options.emplace_back(name, name);
    }
    fillSelect(*m_settingsDocument, "monitor", options);

    options.clear();
    options.emplace_back(
        std::to_string(static_cast<int>(render::GraphicsApi::Auto)),
        render::graphicsApiName(render::GraphicsApi::Auto));
    for (const render::GraphicsApi api : render::Renderer::supportedApis())
    {
        options.emplace_back(std::to_string(static_cast<int>(api)),
                             render::graphicsApiName(api));
    }
    fillSelect(*m_settingsDocument, "graphics_api", options);

    std::vector<render::GpuId> gpus = render::Renderer::gpus();
    m_gpuCount = static_cast<int>(gpus.size());
    gpus.insert(gpus.begin(), render::GpuId{});
    // The saved one stays listed when this API or machine doesn't have it.
    if (std::ranges::find(gpus, m_settings->gpu) == gpus.end())
    {
        gpus.push_back(m_settings->gpu);
    }
    options.clear();
    for (const render::GpuId gpu : gpus)
    {
        options.emplace_back(gpuValue(gpu), gpuLabel(gpu));
    }
    fillSelect(*m_settingsDocument, "gpu", options);

    updateResolutions();
    // Pick the current values again now that the options exist.
    for (const char* name : {"monitor", "graphics_api", "gpu", "gpu_count"})
    {
        m_model.DirtyVariable(name);
    }
}

void Menu::updateResolutions()
{
    std::vector<std::pair<int, int>> sizes =
        Settings::supportedResolutions(m_settings->displayId());
    const std::pair<int, int> current{m_settings->width, m_settings->height};
    if (std::ranges::find(sizes, current) == sizes.end())
    {
        sizes.push_back(current);
        std::ranges::sort(sizes, std::greater<>());
    }
    std::vector<std::pair<std::string, std::string>> options;
    for (const auto& [width, height] : sizes)
    {
        const std::string label = resolutionLabel(width, height);
        options.emplace_back(label, label);
    }
    fillSelect(*m_settingsDocument, "resolution", options);
    m_model.DirtyVariable("resolution");
}

void Menu::updateKeyNames()
{
    m_keyNames.resize(kKeyActionCount);
    for (std::size_t i = 0; i < kKeyActionCount; ++i)
    {
        m_keyNames[i] = std::cmp_equal(i, m_rebinding)
                            ? "Press a key..."
                            : SDL_GetScancodeName(m_settings->keys.keys.at(i));
    }
    // Called once while binding, before the handle exists.
    if (m_model)
    {
        m_model.DirtyVariable("key_names");
    }
}

bool Menu::processEvent(const SDL_Event& event)
{
    if (m_rebinding >= 0)
    {
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
        {
            if (event.key.scancode != SDL_SCANCODE_ESCAPE)
            {
                m_commands->push(
                    RebindKey{.action = static_cast<std::size_t>(m_rebinding),
                              .key = event.key.scancode});
            }
            m_rebinding = -1;
            updateKeyNames();
        }
        if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP)
        {
            return true;
        }
    }
    return m_context != nullptr && processRmlEvent(*m_context, m_window, event);
}

void Menu::resize()
{
    if (m_context == nullptr)
    {
        return;
    }
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(m_window, &width, &height);
    m_context->SetDimensions(Rml::Vector2i(width, height));
    m_context->SetDensityIndependentPixelRatio(
        std::max(SDL_GetWindowDisplayScale(m_window), 1.0F));
}

void Menu::render(render::Renderer& renderer)
{
    if (!visible())
    {
        return;
    }
    if (m_resetPending)
    {
        m_resetPending = false;
        updateChoices();
        m_model.DirtyAllVariables();
    }
    // Commands and the debug overlay change what the settings screen shows.
    if (m_screen == Screen::Settings && changed(m_seen, *m_settings))
    {
        if (m_seen.monitor != m_settings->monitor)
        {
            updateResolutions();
        }
        for (const char* name :
             {"render_distance", "particle_quality", "lod_quality",
              "vegetation_quality", "leaf_style", "vsync", "screen_mode",
              "resolution", "monitor", "graphics_api", "gpu", "restart_needed"})
        {
            m_model.DirtyVariable(name);
        }
        updateKeyNames();
        m_seen = *m_settings;
    }
    m_context->Update();
    renderer.beginUi();
    m_context->Render();
}

} // namespace ekrixi::ui
