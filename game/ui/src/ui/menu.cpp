#include "ui/menu.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <string>

#include "render/renderer.hpp"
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
           a.particleQuality != b.particleQuality;
}

} // namespace

Menu::~Menu()
{
    shutdown();
}

bool Menu::init(SDL_Window* window, render::Renderer& renderer,
                Settings& settings, world::WorldSetup& setup)
{
    m_window = window;
    m_settings = &settings;
    m_setup = &setup;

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

    Settings* settings = m_settings;
    model.BindFunc(
        "render_distance",
        [settings](Rml::Variant& value) { value = settings->renderDistance; },
        [settings](const Rml::Variant& value)
        {
            settings->renderDistance =
                std::clamp(value.Get<int>(), Settings::kMinRenderDistance,
                           Settings::kMaxRenderDistance);
        });
    model.BindFunc(
        "particle_quality", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->particleQuality); },
        [settings](const Rml::Variant& value)
        {
            const int quality = std::clamp(
                value.Get<int>(), 0, static_cast<int>(ParticleQuality::High));
            settings->particleQuality = static_cast<ParticleQuality>(quality);
        });
    model.BindFunc(
        "vsync", [settings](Rml::Variant& value) { value = settings->vsync; },
        [settings](const Rml::Variant& value)
        { settings->vsync = value.Get<bool>(); });
    model.BindFunc(
        "leaf_style", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->leafStyle); },
        [settings](const Rml::Variant& value)
        {
            const int style =
                std::clamp(value.Get<int>(), 0,
                           static_cast<int>(world_renderer::LeafStyle::Mesh));
            settings->leafStyle = static_cast<world_renderer::LeafStyle>(style);
        });
    model.BindFunc(
        "screen_mode", [settings](Rml::Variant& value)
        { value = static_cast<int>(settings->screenMode); },
        [settings](const Rml::Variant& value)
        {
            const int mode = std::clamp(
                value.Get<int>(), 0, static_cast<int>(ScreenMode::Fullscreen));
            settings->screenMode = static_cast<ScreenMode>(mode);
        });
    model.BindFunc(
        "resolution", [settings](Rml::Variant& value)
        { value = resolutionLabel(settings->width, settings->height); },
        [settings](const Rml::Variant& value)
        {
            int width = 0;
            int height = 0;
            if (std::sscanf(value.Get<Rml::String>().c_str(), "%d x %d", &width,
                            &height) == 2)
            {
                settings->width = std::clamp(width, Settings::kMinWindowSize,
                                             Settings::kMaxWindowSize);
                settings->height = std::clamp(height, Settings::kMinWindowSize,
                                              Settings::kMaxWindowSize);
            }
        });
    world::WorldSetup* setup = m_setup;
    model.BindFunc(
        "generator",
        [setup](Rml::Variant& value) { value = static_cast<int>(setup->kind); },
        [setup](const Rml::Variant& value)
        {
            const int kind =
                std::clamp(value.Get<int>(), 0,
                           static_cast<int>(world::GeneratorKind::Flat));
            setup->kind = static_cast<world::GeneratorKind>(kind);
        });
    model.Bind("seed", &m_seedText);
    model.RegisterArray<std::vector<std::string>>();
    model.Bind("tab", &m_tab);
    model.Bind("key_labels", &m_keyLabels);
    model.Bind("key_names", &m_keyNames);
    m_keyLabels.assign(controls::kKeyActionLabels.begin(),
                       controls::kKeyActionLabels.end());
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
            m_rebinding = index >= 0 && index < static_cast<int>(
                                                    controls::kKeyActionCount)
                              ? index
                              : -1;
            updateKeyNames();
        });
    model.BindEventCallback(
        "reset_keys",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            m_settings->keys = controls::KeyBindings{};
            m_rebinding = -1;
            updateKeyNames();
        });
    model.BindEventCallback(
        "reset_graphics", [this](Rml::DataModelHandle, Rml::Event&,
                                 const Rml::VariantList&) { resetGraphics(); });
    model.Bind("paused", &m_paused);

    const auto choose = [this](Action action)
    {
        return [this, action](Rml::DataModelHandle, Rml::Event&,
                              const Rml::VariantList&)
        {
            m_action = action;
        };
    };
    model.BindEventCallback("resume", choose(Action::Resume));
    model.BindEventCallback("main_menu", choose(Action::MainMenu));
    model.BindEventCallback("exit", choose(Action::Exit));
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
    updateResolutions();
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
    if (m_seedText.empty())
    {
        m_setup->seed = randomSeed();
    }
    else if (m_seedText.find_first_not_of("0123456789") == std::string::npos &&
             m_seedText.size() < 20)
    {
        m_setup->seed = std::strtoull(m_seedText.c_str(), nullptr, 10);
    }
    else
    {
        m_setup->seed = std::hash<std::string>{}(m_seedText);
    }
    m_action = Action::Play;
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
    m_settings->save();
    show(m_settingsFrom);
}

void Menu::updateResolutions()
{
    std::vector<std::pair<int, int>> sizes = Settings::supportedResolutions();
    const std::pair<int, int> current{m_settings->width, m_settings->height};
    if (std::ranges::find(sizes, current) == sizes.end())
    {
        sizes.push_back(current);
        std::ranges::sort(sizes, std::greater<>());
    }
    // The options are added from code: ones made by data-for in a <select>
    // get no click handler, so choosing one did nothing.
    auto* select = rmlui_dynamic_cast<Rml::ElementFormControlSelect*>(
        m_settingsDocument->GetElementById("resolution"));
    if (select == nullptr)
    {
        return;
    }
    select->RemoveAll();
    for (const auto& [width, height] : sizes)
    {
        const std::string label = resolutionLabel(width, height);
        select->Add(label, label);
    }
    // Pick the current one again now that the options exist.
    m_model.DirtyVariable("resolution");
}

void Menu::updateKeyNames()
{
    m_keyNames.resize(controls::kKeyActionCount);
    for (std::size_t i = 0; i < controls::kKeyActionCount; ++i)
    {
        m_keyNames[i] = static_cast<int>(i) == m_rebinding
                            ? "Press a key..."
                            : SDL_GetScancodeName(m_settings->keys.keys[i]);
    }
    // Called once while binding, before the handle exists.
    if (m_model)
    {
        m_model.DirtyVariable("key_names");
    }
}

void Menu::resetGraphics()
{
    const Settings defaults;
    m_settings->renderDistance = defaults.renderDistance;
    m_settings->vsync = defaults.vsync;
    m_settings->leafStyle = defaults.leafStyle;
    m_settings->particleQuality = defaults.particleQuality;
    m_settings->screenMode = defaults.screenMode;
    m_settings->width = defaults.width;
    m_settings->height = defaults.height;
    updateResolutions();
    m_model.DirtyAllVariables();
}

Menu::Action Menu::takeAction()
{
    const Action action = m_action;
    m_action = Action::None;
    return action;
}

bool Menu::processEvent(const SDL_Event& event)
{
    if (m_rebinding >= 0)
    {
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
        {
            if (event.key.scancode != SDL_SCANCODE_ESCAPE)
            {
                m_settings->keys.rebind(static_cast<std::size_t>(m_rebinding),
                                        event.key.scancode);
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
    // The debug overlay can change what the settings screen shows.
    if (m_screen == Screen::Settings && changed(m_seen, *m_settings))
    {
        for (const char* name :
             {"render_distance", "particle_quality", "leaf_style", "vsync",
              "screen_mode", "resolution"})
        {
            m_model.DirtyVariable(name);
        }
        m_seen = *m_settings;
    }
    m_context->Update();
    renderer.beginUi();
    m_context->Render();
}

} // namespace ekrixi::ui
