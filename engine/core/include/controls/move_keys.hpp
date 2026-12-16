#ifndef EKRIXI_CONTROLS_MOVE_KEYS_HPP
#define EKRIXI_CONTROLS_MOVE_KEYS_HPP

#include <SDL3/SDL.h>

namespace ekrixi::controls
{

// The physical keys (scancodes) that move the player or camera.
struct MoveKeys
{
    SDL_Scancode forward = SDL_SCANCODE_W;
    SDL_Scancode back = SDL_SCANCODE_S;
    SDL_Scancode left = SDL_SCANCODE_A;
    SDL_Scancode right = SDL_SCANCODE_D;
    SDL_Scancode jump = SDL_SCANCODE_SPACE; // also fly up
};

} // namespace ekrixi::controls

#endif // EKRIXI_CONTROLS_MOVE_KEYS_HPP
