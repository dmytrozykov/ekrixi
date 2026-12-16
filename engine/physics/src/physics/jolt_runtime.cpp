#include "physics/jolt_runtime.hpp"

// Jolt.h must come before the other Jolt headers, which sorting would undo.
// clang-format off
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/RegisterTypes.h>
// clang-format on

namespace ekrixi::physics
{

namespace
{

int& users()
{
    static int count = 0;
    return count;
}

} // namespace

JoltRuntime::JoltRuntime()
{
    if (users()++ == 0)
    {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory(); // NOLINT
        JPH::RegisterTypes();
    }
}

JoltRuntime::~JoltRuntime()
{
    if (--users() == 0)
    {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance; // NOLINT
        JPH::Factory::sInstance = nullptr;
    }
}

} // namespace ekrixi::physics
