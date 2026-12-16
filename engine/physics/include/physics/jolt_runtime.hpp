#ifndef EKRIXI_PHYSICS_JOLT_RUNTIME_HPP
#define EKRIXI_PHYSICS_JOLT_RUNTIME_HPP

namespace ekrixi::physics
{

// Sets up Jolt's process-wide state for as long as a JoltRuntime exists. Jolt
// reads its allocator and type factory from globals that it expects the user
// to create with `new`; this is the one place that does. Create one before any
// other Jolt object and destroy it after them.
class JoltRuntime
{
public:
    JoltRuntime();
    ~JoltRuntime();

    JoltRuntime(const JoltRuntime&) = delete;
    JoltRuntime& operator=(const JoltRuntime&) = delete;
    JoltRuntime(JoltRuntime&&) = delete;
    JoltRuntime& operator=(JoltRuntime&&) = delete;
};

} // namespace ekrixi::physics

#endif // EKRIXI_PHYSICS_JOLT_RUNTIME_HPP
