// Entry point for Windows. Console builds start at main, GUI builds (the ship
// preset) at WinMain; both end up in the same place. SDL_main.h is
// deliberately not used, so SDL doesn't rename either.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "core/application.hpp"

int main(int /*argc*/, char** /*argv*/)
{
    return ekrixi::core::runApplication();
}

int WINAPI WinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/,
                   LPSTR /*commandLine*/, int /*showCommand*/)
{
    return ekrixi::core::runApplication();
}
