#include "physics/physics.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <cstdarg>
#include <iostream>
#include <mutex>

using namespace JPH;

namespace en {
namespace {

namespace Layers {
static constexpr ObjectLayer NON_MOVING = 0;
static constexpr ObjectLayer MOVING = 1;
static constexpr ObjectLayer NUM_LAYERS = 2;
}  // namespace Layers

namespace BroadPhaseLayers {
static constexpr BroadPhaseLayer NON_MOVING(0);
static constexpr BroadPhaseLayer MOVING(1);
static constexpr uint NUM_LAYERS(2);
}  // namespace BroadPhaseLayers

class ObjectLayerPairFilterImpl final : public ObjectLayerPairFilter {
public:
    bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override {
        switch (a) {
            case Layers::NON_MOVING: return b == Layers::MOVING;
            case Layers::MOVING: return true;
            default: return false;
        }
    }
};

class BPLayerInterfaceImpl final : public BroadPhaseLayerInterface {
public:
    BPLayerInterfaceImpl() {
        map_[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
        map_[Layers::MOVING] = BroadPhaseLayers::MOVING;
    }
    uint GetNumBroadPhaseLayers() const override { return BroadPhaseLayers::NUM_LAYERS; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer l) const override { return map_[l]; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(BroadPhaseLayer l) const override {
        return l == BroadPhaseLayers::NON_MOVING ? "NON_MOVING" : "MOVING";
    }
#endif
private:
    BroadPhaseLayer map_[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl final : public ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(ObjectLayer l1, BroadPhaseLayer l2) const override {
        switch (l1) {
            case Layers::NON_MOVING: return l2 == BroadPhaseLayers::MOVING;
            case Layers::MOVING: return true;
            default: return false;
        }
    }
};

void joltInitOnce() {
    static std::once_flag f;
    std::call_once(f, [] {
        RegisterDefaultAllocator();
        Factory::sInstance = new Factory();
        RegisterTypes();
    });
}

inline Vec3 toV(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

}  // namespace

struct PhysicsWorld::Impl {
    struct Init { Init() { joltInitOnce(); } } init;  // antes de qualquer alocacao do Jolt
    BPLayerInterfaceImpl bpInterface;
    ObjectVsBroadPhaseLayerFilterImpl ovbFilter;
    ObjectLayerPairFilterImpl ovoFilter;
    TempAllocatorImpl temp{16 * 1024 * 1024};
    JobSystemSingleThreaded jobs{cMaxPhysicsJobs};
    PhysicsSystem system;
    Ref<CharacterVirtual> character;
    JPH::Vec3 wish = JPH::Vec3::sZero();
    float charVy = 0.0f;
    std::vector<BodyID> bodies;

    Impl() {
        system.Init(4096, 0, 8192, 8192, bpInterface, ovbFilter, ovoFilter);
        system.SetGravity(JPH::Vec3(0, -20.0f, 0));
    }
};

PhysicsWorld::PhysicsWorld() : impl_(new Impl) {}
PhysicsWorld::~PhysicsWorld() {
    auto& bi = impl_->system.GetBodyInterface();
    impl_->character = nullptr;
    for (auto id : impl_->bodies) { bi.RemoveBody(id); bi.DestroyBody(id); }
}

void PhysicsWorld::addStaticMesh(const std::vector<float>& verts, const std::vector<int>& tris) {
    TriangleList list;
    list.reserve(tris.size() / 3);
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        auto p = [&](int k) { return Float3(verts[size_t(tris[i + k]) * 3], verts[size_t(tris[i + k]) * 3 + 1], verts[size_t(tris[i + k]) * 3 + 2]); };
        list.push_back(Triangle(p(0), p(1), p(2)));
    }
    MeshShapeSettings ms(list);
    ShapeSettings::ShapeResult r = ms.Create();
    if (r.HasError()) { std::cerr << "MeshShape: " << r.GetError() << "\n"; return; }
    BodyCreationSettings bs(r.Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING);
    auto& bi = impl_->system.GetBodyInterface();
    BodyID id = bi.CreateAndAddBody(bs, EActivation::DontActivate);
    impl_->bodies.push_back(id);
    impl_->system.OptimizeBroadPhase();
}

void PhysicsWorld::addStaticBox(Vec3 c, Vec3 h, float rotZ) {
    BodyCreationSettings bs(new BoxShape(JPH::Vec3(h.x, h.y, h.z)), RVec3(c.x, c.y, c.z),
                            Quat::sRotation(JPH::Vec3::sAxisZ(), rotZ), EMotionType::Static, Layers::NON_MOVING);
    impl_->bodies.push_back(impl_->system.GetBodyInterface().CreateAndAddBody(bs, EActivation::DontActivate));
    impl_->system.OptimizeBroadPhase();
}

uint32_t PhysicsWorld::addDynamicSphere(Vec3 p, float r) {
    BodyCreationSettings bs(new SphereShape(r), RVec3(p.x, p.y, p.z), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
    bs.mRestitution = 0.1f;
    BodyID id = impl_->system.GetBodyInterface().CreateAndAddBody(bs, EActivation::Activate);
    impl_->bodies.push_back(id);
    return id.GetIndexAndSequenceNumber();
}

Vec3 PhysicsWorld::bodyPosition(uint32_t id) const {
    return toV(JPH::Vec3(impl_->system.GetBodyInterface().GetCenterOfMassPosition(BodyID(id))));
}
Vec3 PhysicsWorld::bodyVelocity(uint32_t id) const {
    return toV(impl_->system.GetBodyInterface().GetLinearVelocity(BodyID(id)));
}

void PhysicsWorld::createCharacter(Vec3 feet, float height, float radius, float maxSlopeDeg) {
    float cyl = height - 2.0f * radius;
    RefConst<Shape> shape = RotatedTranslatedShapeSettings(JPH::Vec3(0, 0.5f * cyl + radius, 0), Quat::sIdentity(),
                                                           new CapsuleShape(0.5f * cyl, radius)).Create().Get();
    Ref<CharacterVirtualSettings> s = new CharacterVirtualSettings();
    s->mMaxSlopeAngle = DegreesToRadians(maxSlopeDeg);
    s->mShape = shape;
    s->mUp = JPH::Vec3::sAxisY();
    s->mSupportingVolume = Plane(JPH::Vec3::sAxisY(), -radius);
    impl_->character = new CharacterVirtual(s, RVec3(feet.x, feet.y, feet.z), Quat::sIdentity(), 0, &impl_->system);
}

void PhysicsWorld::setCharacterWish(float vx, float vz) { impl_->wish = JPH::Vec3(vx, 0, vz); }

void PhysicsWorld::step() {
    auto& I = *impl_;
    const float dt = kFixedDt;
    if (I.character) {
        bool grounded = I.character->GetGroundState() == CharacterVirtual::EGroundState::OnGround;
        float vy = I.character->GetLinearVelocity().GetY();
        vy = (grounded && vy < 0.0f) ? 0.0f : vy + I.system.GetGravity().GetY() * dt;
        I.character->SetLinearVelocity(JPH::Vec3(I.wish.GetX(), vy, I.wish.GetZ()));
        CharacterVirtual::ExtendedUpdateSettings us;
        us.mStickToFloorStepDown = JPH::Vec3(0, -0.5f, 0);
        us.mWalkStairsStepUp = JPH::Vec3(0, 0.4f, 0);
        I.character->ExtendedUpdate(dt, I.system.GetGravity(), us,
                                    I.system.GetDefaultBroadPhaseLayerFilter(Layers::MOVING),
                                    I.system.GetDefaultLayerFilter(Layers::MOVING), {}, {}, I.temp);
    }
    I.system.Update(dt, 1, &I.temp, &I.jobs);
}

Vec3 PhysicsWorld::characterPosition() const { return toV(JPH::Vec3(impl_->character->GetPosition())); }
Vec3 PhysicsWorld::characterVelocity() const { return toV(impl_->character->GetLinearVelocity()); }
bool PhysicsWorld::characterGrounded() const {
    return impl_->character->GetGroundState() == CharacterVirtual::EGroundState::OnGround;
}

}  // namespace en
