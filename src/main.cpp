#include <algorithm>
#include <string_view>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <bgfx/bgfx.h>
#include <bgfx/platform.h>

#include "core/core.hpp"
#include "platform/native_window.hpp"

namespace
{

using ekrixi::core::U16;
using ekrixi::core::U32;

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr U32 kResetFlags = BGFX_RESET_VSYNC;
constexpr bgfx::ViewId kMainView = 0;

void setViewSize(int width, int height)
{
    bgfx::setViewRect(kMainView, 0, 0, static_cast<U16>(width),
                      static_cast<U16>(height));
}

// Prints the version right-aligned on the top text row.
void drawVersion()
{
    constexpr const char* kVersion = "v" EKRIXI_VERSION;
    constexpr int kMargin = 1;

    const int columns = bgfx::getStats()->textWidth;
    const int x =
        columns - static_cast<int>(std::string_view(kVersion).size()) - kMargin;
    bgfx::dbgTextPrintf(static_cast<U16>(std::max(x, 0)), 1, 0x0f,
                        "%s", kVersion);
}

int run(SDL_Window* window)
{
    bgfx::renderFrame();

    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);

    bgfx::Init init;
    init.type = bgfx::RendererType::Count;
    init.resolution.width = static_cast<U32>(width);
    init.resolution.height = static_cast<U32>(height);
    init.resolution.reset = kResetFlags;

    if (!ekrixi::platform::fillPlatformData(window, init.platformData))
    {
        SDL_Log("Failed to get native window handle");
        return 1;
    }

    if (!bgfx::init(init))
    {
        SDL_Log("bgfx::init failed");
        return 1;
    }

    bgfx::setDebug(BGFX_DEBUG_TEXT);
    bgfx::setViewClear(kMainView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
                       0x303030ff, 1.0F, 0);
    setViewSize(width, height);

    bool running = true;
    while (running)
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            switch (event.type)
            {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                width = event.window.data1;
                height = event.window.data2;
                bgfx::reset(static_cast<U32>(width),
                            static_cast<U32>(height), kResetFlags);
                setViewSize(width, height);
                break;
            default:
                break;
            }
        }

        bgfx::touch(kMainView);

        bgfx::dbgTextClear();
        bgfx::dbgTextPrintf(1, 1, 0x0f, "SDL3 + bgfx (%s)",
                            bgfx::getRendererName(bgfx::getRendererType()));
        drawVersion();

        bgfx::frame();
    }

    bgfx::shutdown();
    return 0;
}

} // namespace

int main(int /*argc*/, char** /*argv*/)
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_Window* window =
        SDL_CreateWindow("ekrixi", kWidth, kHeight,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);

    if (window == nullptr)
    {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    const int result = run(window);

    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
