#include <catch2/catch_test_macros.hpp>

#include "controls/key_bindings.hpp"

using ekrixi::controls::KeyAction;
using ekrixi::controls::KeyBindings;

TEST_CASE("rebinding to a free key replaces the old one", "[key_bindings]")
{
    KeyBindings keys;
    keys.rebind(static_cast<std::size_t>(KeyAction::Jump), SDL_SCANCODE_X);
    CHECK(keys[KeyAction::Jump] == SDL_SCANCODE_X);
    CHECK(keys[KeyAction::Forward] == SDL_SCANCODE_W);
}

TEST_CASE("rebinding to a taken key swaps the two actions", "[key_bindings]")
{
    KeyBindings keys;
    keys.rebind(static_cast<std::size_t>(KeyAction::Forward), SDL_SCANCODE_S);
    CHECK(keys[KeyAction::Forward] == SDL_SCANCODE_S);
    CHECK(keys[KeyAction::Back] == SDL_SCANCODE_W);
}
