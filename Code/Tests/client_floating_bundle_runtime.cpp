// [TEMP] [CHOSEN, not recovered] The real PhysicsFloatingBundle::updatePhysics over the sea level of a real
// one-tile HeightmapCluster. Fixtures: the root's collision mesh (a box) and the root node, which records the
// force it is given. No map or device. BF2.exe 0x683150, bf2_w32ded.exe 0x62CB90, ELF 0x82A96C0: the buoyancy
// blend takes its upper bound and the function returns when the submerged fraction is not a number, which is
// what a float with "setHullHeight 0" resting exactly on the water computes (0 / 0).
// Production source: Physics/PhysicsFloatingBundle.cpp
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>
#define private public
#define protected public
#include "../BF2/Game/Objects/Object.h"
#include "../BF2/Game/Objects/ObjectLayoutAccess.h"
#include "../BF2/Game/Objects/Base/SimpleObjectTemplate.h"
#include "../BF2/Game/Objects/RotationalBundleLeaves.h"
#include "../BF2/Math/LocalBoundingBox.h"
#include "../BF2/Physics/BasicPhysicsSystem.h"
#include "../BF2/Physics/Heightmap.h"
#include "../BF2/Physics/HeightmapCluster.h"
#include "../BF2/Physics/ICollisionMesh.h"
#include "../BF2/Physics/PhysicsFloatingBundle.h"
#include "../BF2/Physics/PhysicsNode.h"
#include "../BF2/Physics/PhysicsNodeManager.h"
#undef protected
#undef private
#include "../BF2/Core/EventManager.h"
#include "../BF2/Core/System.h"

namespace dice { namespace hfe { namespace world {
extern IBase* basicPhysicsSystem;
extern IBase* heightmapCluster;
extern PhysicsNodeManager* physicsNodeManager;
} } }

using namespace dice::hfe;
using namespace dice::hfe::world;

namespace {
int checks = 0, failures = 0;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)

bool isNear(float a, float b) { return std::fabs(a - b) < 1.0e-4f; }

// LOD 1 and its bounding box; every slot buoyancy does not reach aborts.
struct BoxMesh : ICollisionMesh
{
    LocalBoundingBox box;

    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int) const override { return 0; }
    void reset() override { std::abort(); }
    CollisionMeshTemplate* getTemplate() const override { std::abort(); }
    std::string getPathAndName() const override { std::abort(); }
    void createMaterialMapping(const IObjectTemplate*) override { std::abort(); }
    bool hasLod(int lod) override { return lod == 1; }
    bool hasWreckGeom() const override { std::abort(); }
    bool setGeometry(bool) override { std::abort(); }
    void executeSetGeometry(bool) override { std::abort(); }
    bool getAdjacentCollisionFaceIndices(int, int, unsigned int,
        BaseVector3<unsigned short, VectorTraits3<unsigned short> >&) const override { std::abort(); }
    unsigned int getVertexCount(int) override { std::abort(); }
    const void* getVertexVector(int) override { std::abort(); }
    int getMaterialForVertex(int, int) override { std::abort(); }
    int getFaceCount(int) override { std::abort(); }
    const void* getFaceVector(int) override { std::abort(); }
    float getBoundingRadius(int) override { std::abort(); }
    const LocalBoundingBox* getBoundingBox(int) override { return &box; }
    bool getDistance(int, bool, const Mat4&, const Mat4&, const Vec3&, const Vec3&, Vec3&, Vec3&,
                     float&, float&, int*, CollisionFaceInfo*, bool, bool) const override { std::abort(); }
    bool getDistancePeek(int, bool, const Mat4&, const Mat4&, const Vec3&, const Vec3&, Vec3&, Vec3&,
                         float&, float&, int*, CollisionFaceInfo*, bool, bool) const override { std::abort(); }
    bool getDistanceToSphere(int, bool, const Mat4&, const Mat4&, const Vec3&, const Vec3&, float,
                             std::vector<Vec3>&, std::vector<Vec3>&, std::vector<float>&,
                             std::vector<float>&, std::vector<int>*) const override { std::abort(); }
    bool getDistanceToCapsules(int, const Mat4&, const Mat4&, const Vec3&, const Vec3&, float,
                               std::vector<Vec3>&, std::vector<Vec3>&,
                               std::vector<float>&) const override { std::abort(); }
    void drawDebugMesh(bool, int, const Mat4&, bool, bool, bool) override { std::abort(); }
    int getEdgeIndexVectorSize(int) const override { std::abort(); }
    const void* getEdgeIndexVector(int) const override { std::abort(); }
    float getMaxBoundingRadius() const override { std::abort(); }
    bool getBoundingBoxMinMax(Vec3&, Vec3&) const override { std::abort(); }
    bool sameInstance(int, int, int, int) const override { std::abort(); }
};

// The boat's own node at rest: only the vertical force it receives matters here.
struct RootNode : PhysicsNode
{
    int forces = 0;
    float vertical = 0.0f;
    int getSleepiness() const override { return 10; }
    const Vec3& getTangentSpeed(const Vec3&) override { return Vec3::getZero(); }
    void addAccelerationAtAbsolutePosition(const Vec3&, const Vec3& force) override
    {
        ++forces;
        vertical = force.y;
    }
};

const float kWater = 100.0f;

// One floater at the given height above the water; returns the root it pushed, or did not.
RootNode* push(float height, float hullHeight)
{
    typedef object_detail::LayoutAccess L;
    SimpleObjectTemplate* objectTemplate = new SimpleObjectTemplate();
    Object* boat = new Object(objectTemplate);
    BoxMesh* mesh = new BoxMesh();
    mesh->box.m_min = Vec3{-3.0f, -1.0f, -10.0f};
    mesh->box.m_max = Vec3{3.0f, 1.0f, 10.0f};
    RootNode* boatNode = new RootNode();
    boatNode->setObject(boat);
    L::flags(boat) |= 0x01000000u;                 // a root, so getRootParent is the object itself
    L::collisionMesh(boat) = mesh;
    L::physicsNode(boat) = boatNode;

    FloatingBundleTemplate* floatTemplate = new FloatingBundleTemplate();
    floatTemplate->m_hullHeight = hullHeight;
    floatTemplate->m_floatMaxLift = 10.0f;
    floatTemplate->m_floatMinLift = 2.0f;
    Object* floater = new Object(objectTemplate);
    floater->m_parent = boat;
    floater->m_flags &= ~0x01000000u;
    // Written directly: setAbsolutePosition would refresh the object manager's grid.
    floater->m_absoluteTransformation = Mat4::getIdentity();
    floater->m_absoluteTransformation.m[13] = kWater + height;
    PhysicsFloatingBundle* node = new PhysicsFloatingBundle(floatTemplate, floater);
    node->setObject(floater);
    L::physicsNode(floater) = node;
    node->updatePhysics(1.0f / 30.0f);
    return boatNode;
}
} // namespace

extern "C" int bf2ClientCheckMain(int, char**)
{
    g_system = new System();
    eventManager = new EventManager();
    physicsNodeManager = new PhysicsNodeManager();
    BasicPhysicsSystem* const physics = new BasicPhysicsSystem();
    physics->setGravity(-9.8199997f);
    basicPhysicsSystem = physics;
    HeightmapCluster* const cluster = new HeightmapCluster();      // never destroyed: the tile is not owned
    cluster->setClusterSize(1);
    cluster->setHeightmapSize(2048);
    Heightmap* const tile = new Heightmap();
    tile->setSize(1025, 1025);
    tile->setScale(Vec3{2.0f, 0.5f, 2.0f});
    tile->setSeaWaterLevel(kWater);
    cluster->m_heightmaps[cluster->getGridIndex(0, 0)] = tile;
    cluster->m_primaryHeightmap = tile;
    heightmapCluster = static_cast<IHeightmapCluster*>(cluster);

    // A one-metre hull: dry from its own height above the water up, then lifted by how deep it sits.
    CHECK(push(1.5f, 1.0f)->forces == 0);
    CHECK(push(1.0f, 1.0f)->forces == 0);
    {
        RootNode* const half = push(0.5f, 1.0f);   // half under: half of the lift between 2 and 10
        CHECK(half->forces == 1 && isNear(half->vertical, 3.0f));
        RootNode* const full = push(-4.0f, 1.0f);
        CHECK(full->forces == 1 && isNear(full->vertical, 10.0f));
    }

    // No hull height: out or in, and nothing exactly on the surface, where the fraction is 0 / 0.
    CHECK(push(0.5f, 0.0f)->forces == 0);
    CHECK(push(0.0f, 0.0f)->forces == 0);
    {
        RootNode* const under = push(-0.5f, 0.0f);   // the blend is 0 * infinity: the largest lift
        CHECK(under->forces == 1 && isNear(under->vertical, 10.0f));
    }
    CHECK(push(std::numeric_limits<float>::quiet_NaN(), 1.0f)->forces == 0);

    std::printf("floating bundle: %d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
