#include "core/application.hpp"

#include <algorithm>
#include <utility>

#include <tracy/Tracy.hpp>

namespace ekrixi::core
{

Application::Application(Config config) : m_config(std::move(config)) {}

Application::~Application() = default;

int Application::run()
{
    if (!m_window.create(m_config.title.c_str(), m_config.width,
                         m_config.height))
    {
        return 1;
    }
    if (!onInit())
    {
        return 1;
    }

    m_running = true;
    const auto freq = static_cast<F64>(SDL_GetPerformanceFrequency());
    U64 lastTicks = SDL_GetPerformanceCounter();

    while (m_running)
    {
        m_input.beginFrame();

        {
            ZoneNamedN(eventsZone, "events", true);
            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                m_input.handleEvent(event);
                if (event.type == SDL_EVENT_QUIT)
                {
                    quit();
                }
                onEvent(event);
            }
        }

        const U64 nowTicks = SDL_GetPerformanceCounter();
        const auto dt = static_cast<F32>(
            std::min(static_cast<F64>(nowTicks - lastTicks) / freq, 0.1));
        lastTicks = nowTicks;

        {
            ZoneNamedN(updateZone, "update", true);
            onUpdate(dt);
        }
        {
            ZoneNamedN(renderZone, "render", true);
            onRender();
        }
        FrameMark;
    }

    onShutdown();
    return 0;
}

int runApplication()
{
    const std::unique_ptr<Application> app = createApplication();
    return app ? app->run() : 1;
}

} // namespace ekrixi::core
