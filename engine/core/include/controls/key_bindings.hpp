#ifndef EKRIXI_CONTROLS_KEY_BINDINGS_HPP
#define EKRIXI_CONTROLS_KEY_BINDINGS_HPP

#include <array>
#include <cstddef>
#include <cstdint>

#include <SDL3/SDL.h>

namespace ekrixi::controls
{

// The actions whose key the player can change.
enum class KeyAction : std::uint8_t
{
    Forward,
    Back,
    Left,
    Right,
    Jump, // also fly up
    Inventory,
    Count,
};

inline constexpr std::size_t kKeyActionCount =
    static_cast<std::size_t>(KeyAction::Count);

inline constexpr std::array<const char*, kKeyActionCount> kKeyActionLabels{
    "Forward", "Back", "Left", "Right", "Jump", "Inventory"};

// Which physical key (scancode) triggers each action. Default-constructed it
// is the stock layout, so `KeyBindings{}` also means "reset".
struct KeyBindings
{
    std::array<SDL_Scancode, kKeyActionCount> keys{
        SDL_SCANCODE_W, SDL_SCANCODE_S,     SDL_SCANCODE_A,
        SDL_SCANCODE_D, SDL_SCANCODE_SPACE, SDL_SCANCODE_E};

    [[nodiscard]] SDL_Scancode operator[](KeyAction action) const
    {
        return keys.at(static_cast<std::size_t>(action));
    }

    // Gives `key` to action `index`. A key is one action's at a time, so the
    // action that had it gets the key `index` had.
    void rebind(std::size_t index, SDL_Scancode key)
    {
        for (SDL_Scancode& other : keys)
        {
            if (other == key)
            {
                other = keys.at(index);
            }
        }
        keys.at(index) = key;
    }
};

} // namespace ekrixi::controls

#endif // EKRIXI_CONTROLS_KEY_BINDINGS_HPP
