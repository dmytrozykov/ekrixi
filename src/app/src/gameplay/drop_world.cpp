#include "gameplay/drop_world.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <utility>

// Jolt.h must come before the other Jolt headers, which sorting would undo.
// clang-format off
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
// clang-format on

namespace ekrixi::gameplay
{

namespace
{

using core::F32;
using core::F64;
using core::I32;

constexpr F32 kStep = 1.0F / 60.0F;
// A long frame is simulated as if it were this long, so a hitch cannot make
// a drop tunnel through the ground.
constexpr F32 kMaxFrame = 0.05F;
// Fastest a drop moves, blocks per second: less than a block in three steps.
constexpr F32 kMaxSpeed = 20.0F;
constexpr F32 kItemSize = 0.25F;
constexpr F32 kDebrisSize = 0.2F;
constexpr F32 kSpinSpeed = 2.5F; // radians per second

constexpr JPH::ObjectLayer kLayerTerrain = 0;
constexpr JPH::ObjectLayer kLayerDrop = 1;
constexpr JPH::uint kMaxBodies = 8192;
constexpr JPH::uint kTempBytes = 10U * 1024U * 1024U;

// Sets up Jolt's process-wide state for as long as a DropWorld exists. Jolt
// reads its allocator and type factory from globals that it expects the user
// to create with `new`; this is the one place that does.
class JoltRuntime
{
public:
    JoltRuntime()
    {
        if (users()++ == 0)
        {
            JPH::RegisterDefaultAllocator();
            JPH::Factory::sInstance = new JPH::Factory(); // NOLINT
            JPH::RegisterTypes();
        }
    }

    ~JoltRuntime()
    {
        if (--users() == 0)
        {
            JPH::UnregisterTypes();
            delete JPH::Factory::sInstance; // NOLINT
            JPH::Factory::sInstance = nullptr;
        }
    }

    JoltRuntime(const JoltRuntime&) = delete;
    JoltRuntime& operator=(const JoltRuntime&) = delete;
    JoltRuntime(JoltRuntime&&) = delete;
    JoltRuntime& operator=(JoltRuntime&&) = delete;

private:
    static int& users()
    {
        static int count = 0;
        return count;
    }
};

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface
{
public:
    static constexpr JPH::BroadPhaseLayer kTerrain{0};
    static constexpr JPH::BroadPhaseLayer kDrop{1};

    [[nodiscard]] JPH::uint GetNumBroadPhaseLayers() const override
    {
        return 2;
    }

    [[nodiscard]] JPH::BroadPhaseLayer
    GetBroadPhaseLayer(JPH::ObjectLayer layer) const override
    {
        return layer == kLayerTerrain ? kTerrain : kDrop;
    }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char*
    GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override
    {
        return layer == kTerrain ? "terrain" : "drop";
    }
#endif
};

// Drops collide with the terrain and nothing else, not even each other.
class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter
{
public:
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer layer,
                                     JPH::BroadPhaseLayer other) const override
    {
        return layer == kLayerDrop && other == BroadPhaseLayers::kTerrain;
    }
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter
{
public:
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer a,
                                     JPH::ObjectLayer b) const override
    {
        return a != b;
    }
};

struct CellHash
{
    std::size_t operator()(const Cell& cell) const
    {
        const auto mix = [](std::size_t h, I32 v)
        {
            return (h * 0x9E3779B1U) ^ static_cast<std::size_t>(v);
        };
        return mix(mix(mix(17, cell.x), cell.y), cell.z);
    }
};

JPH::Vec3 toJolt(const std::array<F32, 3>& v)
{
    return {v.at(0), v.at(1), v.at(2)};
}

I32 floorToInt(F32 value)
{
    return static_cast<I32>(std::floor(value));
}

} // namespace

// Jolt's members are over-aligned, so the padding is not ours to tune.
struct DropWorld::Impl // NOLINT(clang-analyzer-optin.performance.Padding)
{
    struct Drop
    {
        JPH::BodyID body;
        world::BlockId block = world::kAir;
        bool item = false;
        core::U8 shape = 0;
        F32 size = 1.0F;
        F32 age = 0.0F;
        F32 life = 0.0F;
    };

    explicit Impl(core::U32 seed)
        : random(seed),
          tempAllocator(kTempBytes),
          jobs(JPH::cMaxPhysicsJobs),
          bodies(system.GetBodyInterface())
    {
        constexpr JPH::uint kMaxPairs = 4096;
        constexpr JPH::uint kMaxContacts = 4096;
        system.Init(kMaxBodies, 0, kMaxPairs, kMaxContacts, layers,
                    objectVsBroadPhase, objectPairs);
        system.SetGravity({0.0F, -20.0F, 0.0F});
    }

    ~Impl() { clear(); }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;

    F32 uniform(F32 low, F32 high)
    {
        return std::uniform_real_distribution<F32>(low, high)(random);
    }

    void spawn(world::BlockId block, bool item, F32 size,
               const std::array<F32, 3>& position,
               const std::array<F32, 3>& velocity, F32 life)
    {
        if (drops.size() >= kMaxDrops)
        {
            evictOldest();
        }
        const JPH::RefConst<JPH::Shape> shape =
            new JPH::BoxShape(JPH::Vec3::sReplicate(size * 0.5F));
        JPH::BodyCreationSettings settings(
            shape, toJolt(position), JPH::Quat::sIdentity(),
            JPH::EMotionType::Dynamic, kLayerDrop);
        settings.mRestitution = 0.35F;
        settings.mFriction = 0.7F;
        settings.mMaxLinearVelocity = kMaxSpeed;
        if (item)
        {
            // Items stay upright, so they can spin for show on the ground.
            settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX |
                                    JPH::EAllowedDOFs::TranslationY |
                                    JPH::EAllowedDOFs::TranslationZ;
        }
        else
        {
            settings.mAngularDamping = 0.4F;
        }
        const JPH::BodyID id =
            bodies.CreateAndAddBody(settings, JPH::EActivation::Activate);
        bodies.SetLinearVelocity(id, toJolt(velocity));
        if (!item)
        {
            bodies.SetAngularVelocity(id, {uniform(-12.0F, 12.0F),
                                           uniform(-12.0F, 12.0F),
                                           uniform(-12.0F, 12.0F)});
        }
        drops.push_back({.body = id,
                         .block = block,
                         .item = item,
                         .shape = static_cast<core::U8>(random() & 0xFFU),
                         .size = size,
                         .age = 0.0F,
                         .life = life});
    }

    void remove(std::size_t index)
    {
        bodies.RemoveBody(drops.at(index).body);
        bodies.DestroyBody(drops.at(index).body);
        drops.erase(drops.begin() + static_cast<std::ptrdiff_t>(index));
    }

    // Drops are kept oldest first.
    void evictOldest()
    {
        const auto debris = std::ranges::find_if(drops, [](const Drop& drop)
                                                 { return !drop.item; });
        remove(static_cast<std::size_t>(
            debris != drops.end() ? debris - drops.begin() : 0));
    }

    [[nodiscard]] std::array<F32, 3> position(const Drop& drop) const
    {
        const JPH::RVec3 p = bodies.GetCenterOfMassPosition(drop.body);
        return {p.GetX(), p.GetY(), p.GetZ()};
    }

    // Removes the drops that are in unloaded terrain.
    void discardUnloaded(const TerrainQuery& terrain)
    {
        for (std::size_t i = drops.size(); i-- > 0;)
        {
            const std::array<F32, 3> p = position(drops.at(i));
            if (terrain(floorToInt(p.at(0)), floorToInt(p.at(1)),
                        floorToInt(p.at(2))) == Terrain::Unloaded)
            {
                remove(i);
            }
        }
    }

    // The cells next to a drop that something has to hold it up against.
    [[nodiscard]] std::unordered_set<Cell, CellHash>
    wantedCells(const TerrainQuery& terrain) const
    {
        std::unordered_set<Cell, CellHash> wanted;
        for (const Drop& drop : drops)
        {
            const std::array<F32, 3> p = position(drop);
            const I32 cx = floorToInt(p.at(0));
            const I32 cy = floorToInt(p.at(1));
            const I32 cz = floorToInt(p.at(2));
            for (I32 dx = -1; dx <= 1; ++dx)
            {
                for (I32 dy = -1; dy <= 1; ++dy)
                {
                    for (I32 dz = -1; dz <= 1; ++dz)
                    {
                        if (terrain(cx + dx, cy + dy, cz + dz) != Terrain::Open)
                        {
                            wanted.insert({cx + dx, cy + dy, cz + dz});
                        }
                    }
                }
            }
        }
        return wanted;
    }

    // Keeps a box body in every cell of `wanted`, and none elsewhere.
    void syncCells(const std::unordered_set<Cell, CellHash>& wanted)
    {
        bool removed = false;
        for (auto it = cells.begin(); it != cells.end();)
        {
            if (wanted.contains(it->first))
            {
                ++it;
                continue;
            }
            bodies.RemoveBody(it->second);
            bodies.DestroyBody(it->second);
            it = cells.erase(it);
            removed = true;
        }
        if (removed)
        {
            // Something may have been resting on what is gone.
            for (const Drop& drop : drops)
            {
                bodies.ActivateBody(drop.body);
            }
        }

        const JPH::RefConst<JPH::Shape> block =
            new JPH::BoxShape(JPH::Vec3::sReplicate(0.5F));
        for (const Cell& cell : wanted)
        {
            if (cells.contains(cell))
            {
                continue;
            }
            const JPH::BodyCreationSettings settings(
                block,
                JPH::RVec3(static_cast<F32>(cell.x) + 0.5F,
                           static_cast<F32>(cell.y) + 0.5F,
                           static_cast<F32>(cell.z) + 0.5F),
                JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                kLayerTerrain);
            cells.emplace(cell, bodies.CreateAndAddBody(
                                    settings, JPH::EActivation::DontActivate));
        }
    }

    void clear()
    {
        while (!drops.empty())
        {
            remove(drops.size() - 1);
        }
        for (const auto& [cell, id] : cells)
        {
            bodies.RemoveBody(id);
            bodies.DestroyBody(id);
        }
        cells.clear();
    }

    // First, so the runtime outlives everything that needs it.
    JoltRuntime runtime;
    std::mt19937 random;
    BroadPhaseLayers layers;
    ObjectVsBroadPhase objectVsBroadPhase;
    ObjectPairs objectPairs;
    JPH::TempAllocatorImpl tempAllocator;
    JPH::JobSystemSingleThreaded jobs;
    JPH::PhysicsSystem system;
    JPH::BodyInterface& bodies;
    // Oldest first.
    std::vector<Drop> drops;
    std::unordered_map<Cell, JPH::BodyID, CellHash> cells;
    F32 pending = 0.0F;
};

DropWorld::DropWorld(core::U32 seed) : m_impl(std::make_unique<Impl>(seed)) {}

DropWorld::~DropWorld() = default;

void DropWorld::spawnBreak(world::BlockId block, const Cell& cell)
{
    Impl& impl = *m_impl;
    const std::array<F32, 3> centre = {static_cast<F32>(cell.x) + 0.5F,
                                       static_cast<F32>(cell.y) + 0.5F,
                                       static_cast<F32>(cell.z) + 0.5F};
    spawnItem(block, centre,
              {impl.uniform(-0.8F, 0.8F), 3.0F, impl.uniform(-0.8F, 0.8F)});
    for (int i = 0; i < kDebrisPerBlock; ++i)
    {
        const std::array<F32, 3> at = {centre.at(0) + impl.uniform(-0.3F, 0.3F),
                                       centre.at(1) + impl.uniform(-0.3F, 0.3F),
                                       centre.at(2) +
                                           impl.uniform(-0.3F, 0.3F)};
        spawnDebris(block, at,
                    {impl.uniform(-2.5F, 2.5F), impl.uniform(2.0F, 4.5F),
                     impl.uniform(-2.5F, 2.5F)});
    }
}

void DropWorld::spawnItem(world::BlockId block,
                          const std::array<F32, 3>& position,
                          const std::array<F32, 3>& velocity)
{
    m_impl->spawn(block, true, kItemSize, position, velocity, kItemLife);
}

void DropWorld::spawnDebris(world::BlockId block,
                            const std::array<F32, 3>& position,
                            const std::array<F32, 3>& velocity)
{
    m_impl->spawn(block, false, kDebrisSize, position, velocity,
                  m_impl->uniform(0.8F, 1.4F));
}

void DropWorld::step(F32 dt, const TerrainQuery& terrain)
{
    Impl& impl = *m_impl;
    dt = std::min(dt, kMaxFrame);

    impl.discardUnloaded(terrain);
    impl.syncCells(impl.wantedCells(terrain));

    impl.pending += dt;
    while (impl.pending >= kStep)
    {
        impl.pending -= kStep;
        impl.system.Update(kStep, 1, &impl.tempAllocator, &impl.jobs);
    }

    for (std::size_t i = impl.drops.size(); i-- > 0;)
    {
        Impl::Drop& drop = impl.drops.at(i);
        drop.age += dt;
        if (drop.age >= drop.life)
        {
            impl.remove(i);
        }
    }
}

void DropWorld::collect(const std::array<F64, 3>& body, Inventory& inventory)
{
    Impl& impl = *m_impl;
    for (std::size_t i = impl.drops.size(); i-- > 0;)
    {
        const Impl::Drop& drop = impl.drops.at(i);
        if (!drop.item || drop.age < kPickupDelay ||
            !inventory.canAccept(drop.block))
        {
            continue;
        }
        const std::array<F32, 3> p = impl.position(drop);
        const F64 dx = static_cast<F64>(p.at(0)) - body.at(0);
        const F64 dy = static_cast<F64>(p.at(1)) - body.at(1);
        const F64 dz = static_cast<F64>(p.at(2)) - body.at(2);
        if ((dx * dx) + (dy * dy) + (dz * dz) <= kPickupRange * kPickupRange)
        {
            inventory.add(drop.block, 1);
            impl.remove(i);
        }
    }
}

void DropWorld::clear()
{
    m_impl->clear();
    m_impl->pending = 0.0F;
}

std::size_t DropWorld::itemCount() const
{
    return static_cast<std::size_t>(std::ranges::count_if(
        m_impl->drops, [](const Impl::Drop& drop) { return drop.item; }));
}

std::vector<DropView> DropWorld::views() const
{
    const Impl& impl = *m_impl;
    std::vector<DropView> result;
    result.reserve(impl.drops.size());
    for (const Impl::Drop& drop : impl.drops)
    {
        DropView view{.block = drop.block,
                      .position = impl.position(drop),
                      .scale = drop.size,
                      .item = drop.item,
                      .shape = drop.shape};
        const JPH::Quat q = drop.item
                                ? JPH::Quat::sRotation(JPH::Vec3::sAxisY(),
                                                       drop.age * kSpinSpeed)
                                : impl.bodies.GetRotation(drop.body);
        view.rotation = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
        result.push_back(view);
    }
    return result;
}

} // namespace ekrixi::gameplay
