// [CHOSEN, not recovered] docs/navmesh.md.

#include "BFNavmeshWorld.h"
#include "AITemplate.h"
#include "AITemplateManager.h"
#include "AITemplateMobile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <ctime>
#include <set>

#include "../../../Core/Ids.h"
#include "../../../Core/LoadStat.h"
#include "../../../Core/LoadTimeline.h"
#include "../../../Core/SettingsRepostitory.h"
#include "../../../Game/GameLogic/CombatArea.h"
#include "../../../Game/GameLogic/CombatAreaManager.h"
#include "../../../Game/GameLogic/SpawnSystem/SpawnGroup.h"
#include "../../../Game/GameLogic/SpawnSystem/SpawnManager.h"
#include "../../../Game/GameServer/ServerSettings.h"
#include "../../../Game/IGameLogic.h"
#include "../../../Game/MapList.h"
#include "../../../Game/NavmeshPreparation.h"
#include "../../../Game/Objects/Base/SimpleObjectTemplate.h"
#include "../../../Game/Objects/Game/SupplyObject.h"
#include "../../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../../Game/Objects/EngineTemplate.h"
#include "../../../Game/Objects/IControlPointTemplate.h"
#include "../../../Game/Objects/IObject.h"
#include "../../../Game/Objects/IObjectSpawner.h"
#include "../../../Game/Objects/IObjectTemplate.h"
#include "../../../Game/Objects/IPlayer.h"
#include "../../../Game/Objects/IPlayerControlObjectTemplate.h"
#include "../../../Game/Objects/ISpawnPoint.h"
#include "../../../Game/Objects/ObjectLayoutAccess.h"
#include "../../../Game/Objects/ObjectSpawnerTemplate.h"
#include "../../../Game/Objects/RotationalBundleTemplate.h"
#include "../../../IO/Console/Console.h"
#include "../../../IO/File/FileManager.h"
#include "../../../IO/File/IFileSystem.h"
#include "../../../Math/LocalBoundingBox.h"
#include "../../../Physics/CollisionGeometry.h"
#include "../../../Physics/CollisionMeshTemplate.h"
#include "../../../Physics/Heightmap.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Physics/ICollisionMesh.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Physics/IResponsePhysics.h"
#include "../../../Physics/Material.h"
#include "../../../Physics/MaterialManager.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"

namespace dice {
namespace hfe {

extern IBase* spawnManager;             // Core/Globals.cpp, as the two below
namespace world { extern IBase* heightmapCluster; extern IBase* materialManager; }

namespace ai {

namespace {

typedef world::object_detail::LayoutAccess Layout;
typedef std::map<unsigned int, world::IObject*> Objects;

const unsigned int kSoldierLod = 2, kVehicleLod = 1;
// Soldier::initPhysics puts a living soldier in groups 1 and 2; bit 16 is the one his ragdoll and what ignores him carry.
// Whatever shares a group with him lets him through.
const unsigned int kSoldierGroups = 1u | 2u | 16u;

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

// The shape the engine tests `lod` with, once for every object that has it.
int shapeOf(world::ICollisionMesh* mesh, int lod, std::vector<NavmeshShape>& shapes, std::map<const void*, int>& known)
{
    const int count = mesh->getFaceCount(lod);
    const world::CollisionFace* const faces = static_cast<const world::CollisionFace*>(mesh->getFaceVector(lod));
    const Vec3* const points = static_cast<const Vec3*>(mesh->getVertexVector(lod));
    const unsigned int size = mesh->getVertexCount(lod);
    if (count <= 0 || !faces || !points || !size)
        return -1;
    const std::map<const void*, int>::const_iterator found = known.find(faces);
    if (found != known.end())
        return found->second;

    const world::CollisionMeshTemplate* const source = mesh->getTemplate();
    const int rank = static_cast<int>(shapes.size());
    shapes.push_back(NavmeshShape());
    NavmeshShape& shape = shapes.back();
    shape.points.assign(points, points + size);
    shape.corners.reserve(count * 3);
    shape.materials.reserve(count);
    for (int i = 0; i < count; ++i)
    {
        const unsigned short corner[3] = {static_cast<unsigned short>(faces[i].v0), static_cast<unsigned short>(faces[i].v1),
                                          static_cast<unsigned short>(faces[i].v2)};
        if (corner[0] >= size || corner[1] >= size || corner[2] >= size)
            continue;
        shape.corners.insert(shape.corners.end(), corner, corner + 3);
        const unsigned short material = faces[i].material;
        shape.materials.push_back(!source->m_materialIndex ? material
                                  : material < source->m_materialCount ? source->m_materialIndex[material] : 0);
    }
    known[faces] = rank;
    return rank;
}

// The parts of one object that stop somebody, as SoldierResponsePhysics and ResponsePhysicsManager pick them.
void partsOf(world::IObject* root, unsigned int number, std::vector<NavmeshShape>& shapes, std::map<const void*, int>& known,
             std::vector<NavmeshSolid>& out)
{
    unsigned int rank = 0;
    for (world::IResponsePhysics* part = static_cast<world::IResponsePhysics*>(Layout::responsePhysics(root)); part;
         part = part->getNextToCheck(), ++rank)
    {
        const unsigned int kind = part->getClassID();
        world::IObject* const object = part->getObject();
        if ((kind != world::CID_ResponsePhysics && kind != world::CID_StaticResponsePhysics) || (Layout::flags(object) & 1u))
            continue;
        world::ICollisionMesh* const mesh = static_cast<world::ICollisionMesh*>(Layout::collisionMesh(object));
        if (!mesh)
            continue;
        NavmeshSolid solid;
        solid.object = number;
        solid.part = rank;
        solid.soldier = object->hasCollisionLod(kSoldierLod) && !(part->getCollisionGroups() & kSoldierGroups)
                            ? shapeOf(mesh, kSoldierLod, shapes, known) : -1;
        solid.vehicle = object->hasCollisionLod(kVehicleLod) ? shapeOf(mesh, kVehicleLod, shapes, known) : -1;
        if (solid.soldier < 0 && solid.vehicle < 0)
            continue;
        std::memcpy(solid.place, object->getAbsoluteTransformation().m, sizeof(solid.place));
        solid.name = root->getTemplate()->getName().c_str();
        out.push_back(solid);
    }
}

// Not shots, people, what they drop or ropes: those stop nobody for long.
bool mayBeSolid(world::IObject* object)
{
    const unsigned int kind = object->getTemplate()->getClassID();
    return kind != world::CID_ZiplineTemplate && kind != world::CID_ZiplineRopeTemplate && kind != world::CID_SoldierTemplate
        && kind != world::CID_KitTemplate && !object->queryInterface(world::IID_IProjectileObject);
}

bool isSolid(world::IObject* object)
{
    return (Layout::flags(object) & 0x100u) && Layout::responsePhysics(object) && mayBeSolid(object);
}

bool canMove(world::IObject* object)
{
    const world::IPhysicsNode* const node = static_cast<const world::IPhysicsNode*>(Layout::physicsNode(object));
    return node && node->getIsMobile();
}

world::IArmorGLComp* armourOf(world::IObject* object)
{
    return static_cast<world::IArmorGLComp*>(object->queryComponent(world::IID_IArmorGLComp, world::IID_IArmorGLComp));
}

// KindScenery for what moves and is no vehicle: nobody can tell where it will be.
NavmeshKind kindOf(world::IObject* object, bool& driven)
{
    driven = false;
    if (object->getTemplate()->getClassID() == world::CID_ControlPointTemplate)
        return KindFlag;
    const bool moves = canMove(object);
    const world::IPlayerControlObject* const seat =
        static_cast<const world::IPlayerControlObject*>(object->queryInterface(world::IID_IPlayerControlObject));
    if (seat && moves)
    {
        driven = seat->isOccupied() && seat->getOccupingPlayer();
        world::IArmorGLComp* const armour = armourOf(object);
        return armour && armour->getStatus() > 0 ? KindWreck : KindVehicle;
    }
    return moves ? KindScenery : seat ? KindGun : armourOf(object) ? KindDestructible : KindThing;
}

struct Wheel
{
    float x, z;                                 // in the frame of its vehicle
    float angle;                                // degrees it turns with the steering, 0 for not at all
};

// The wheels of a vehicle, and the kinds of its engines, one bit field for all of them (EngineType).
void wheelsOf(world::IObject* object, const Mat4& root, float angle, std::vector<Wheel>& wheels, unsigned int& engines)
{
    const unsigned int kind = object->getTemplate()->getClassID();
    if (kind == world::CID_EngineTemplate)
        engines |= static_cast<unsigned int>(static_cast<const world::EngineTemplate*>(object->getTemplate())->getEngineType());
    else if (kind == world::CID_RotationalBundleTemplate)
    {
        const world::RotationalBundleTemplate* const bundle = static_cast<const world::RotationalBundleTemplate*>(object->getTemplate());
        if (bundle->getInputToYaw() == io::PIYaw)
            angle = std::max(std::fabs(bundle->m_minRotation.x), std::fabs(bundle->m_maxRotation.x));
    }
    else if (kind == world::CID_SpringTemplate)
    {
        const Vec3& at = object->getAbsolutePosition();
        const float x = at.x - root.m[12], y = at.y - root.m[13], z = at.z - root.m[14];
        const Wheel wheel = {x * root.m[0] + y * root.m[1] + z * root.m[2], x * root.m[8] + y * root.m[9] + z * root.m[10], angle};
        wheels.push_back(wheel);
    }
    for (world::IObject* part = object->getChild(); part; part = Layout::sibling(part))
        wheelsOf(part, root, angle, wheels, engines);
}

// What stays the same of it. A wheeled one turns about the axle that does not steer; its tyres slip, so that its tightest bend
// is a fifth wider than its wheels alone would have it (measured on ten of them, docs/navmesh.md).
bool buildOf(world::IObject* object, NavmeshVehicle& out)
{
    world::ICollisionMesh* const mesh = static_cast<world::ICollisionMesh*>(Layout::collisionMesh(object));
    const LocalBoundingBox* const box = mesh && object->hasCollisionLod(kVehicleLod) ? mesh->getBoundingBox(kVehicleLod) : 0;
    if (!box)
        return false;
    out = NavmeshVehicle();
    out.object = object->getObjectId();
    out.low = box->m_min;
    out.high = box->m_max;
    std::vector<Wheel> wheels;
    unsigned int engines = 0;
    wheelsOf(object, object->getAbsoluteTransformation(), 0.0f, wheels, engines);
    out.tracked = !wheels.empty() && (engines & 6u) == 6u;
    out.wheels = !wheels.empty() && !out.tracked && (engines & 2u);
    out.sails = !out.tracked && !out.wheels && (engines & 8u);
    if (out.tracked)
    {
        for (std::size_t i = 0; i < wheels.size(); ++i)
            out.axle += wheels[i].z / wheels.size();
        return true;
    }
    float steers = 0.0f, stays = 0.0f, angle = 0.0f;
    int steering = 0;
    for (std::size_t i = 0; i < wheels.size(); ++i)
    {
        steering += wheels[i].angle != 0.0f;
        (wheels[i].angle != 0.0f ? steers : stays) += wheels[i].z;
        angle = std::max(angle, wheels[i].angle);
    }
    const int fixed = static_cast<int>(wheels.size()) - steering;
    if (!out.wheels || !steering || !fixed)
        return true;
    const bool byFront = steers / steering > stays / fixed;
    float far = 0.0f, near = 0.0f;                          // the outermost axle that steers, and the outermost that does not
    bool any[2] = {false, false};
    for (std::size_t i = 0; i < wheels.size(); ++i)
    {
        const bool turns = wheels[i].angle != 0.0f;
        float& axle = turns ? far : near;
        const bool outer = (wheels[i].z > axle) == (turns == byFront);
        axle = !any[turns] || outer ? wheels[i].z : axle;
        any[turns] = true;
    }
    out.axle = near;
    out.turn = 1.2f * std::fabs(far - near) / std::tan(std::max(5.0f, std::min(angle, 80.0f)) * 0.0174533f);
    return true;
}

// Those a map has taken away with Object.disableChildren are still there, switched off: nobody sees or touches them.
// Not by the ladder's own bounds: it works them out once, from what stands there by then, when the first soldier touches it.
// A map has them as parts of its buildings, and by themselves against a wall.
void laddersOf(world::IObject* object, std::vector<NavmeshLadder>& out)
{
    const bool isThere = object->getTemplate()->getClassID() == world::CID_LadderTemplate && (Layout::flags(object) & 0x101u) == 0x100u;
    world::ICollisionMesh* const mesh = isThere ? static_cast<world::ICollisionMesh*>(Layout::collisionMesh(object)) : 0;
    if (const LocalBoundingBox* const box = mesh ? mesh->getBoundingBox(kSoldierLod) : 0)
    {
        const Mat4& place = object->getAbsoluteTransformation();
        NavmeshLadder one;
        one.foot = one.top = object->getAbsolutePosition();
        one.foot.y += box->m_min.y;
        one.top.y += box->m_max.y;
        one.facing.x = place.m[8];
        one.facing.y = place.m[9];
        one.facing.z = place.m[10];
        out.push_back(one);
    }
    for (world::IObject* part = object->getChild(); part; part = Layout::sibling(part))
        laddersOf(part, out);
}

bool isWater(world::IObject* object)
{
    world::IObjectTemplate* const kind =
        static_cast<world::IObjectTemplate*>(object->getTemplate()->queryInterface(world::IID_IObjectTemplate));
    if (!kind || !(Layout::flags(object) & 0x100u) || !object->hasCollisionLod(0))
        return false;
    const std::vector<std::pair<std::string, unsigned int> >& materials = *static_cast<world::ObjectTemplate*>(kind)->getMaterialVector();
    for (std::size_t i = 0; i < materials.size(); ++i)
    {
        world::Material* const material =
            static_cast<world::MaterialManager*>(world::materialManager)->getMaterialPtr(materials[i].second);
        if (material && material->getHasWaterPhysics())
            return true;
    }
    return false;
}

// The rivers and pools a map has as objects become water of the ground at the end of its loading, on the same event as this
// and maybe after it (HeightmapCluster::handleEvent). Done here as well, the second time gives the same; but not once those
// objects are switched off, which the engine does last.
void bakeWater(world::IHeightmap* map, const Objects& objects)
{
    bool waits = false;
    for (Objects::const_iterator it = objects.begin(); it != objects.end() && !waits; ++it)
        waits = isWater(it->second);
    if (!waits)
        return;
    std::vector<world::IObject*> baked;
    world::objectManager->updateObjectsInGrid();
    map->compileWaterMeshesIntoHeightmap(baked);
}

void groundOf(world::IHeightmap* map, NavmeshGround& out)
{
    map->getSize(out.width, out.depth);
    const Vec3& scale = map->getScale();
    int x, z;
    map->getPos(x, z);
    const int halfX = out.width / 2, halfZ = out.depth / 2;
    out.step = scale.x;
    out.originX = static_cast<float>(x) - halfX * scale.x;
    out.originZ = static_cast<float>(z) - halfZ * scale.z;
    out.heights.resize(static_cast<std::size_t>(out.width) * out.depth);
    for (int j = 0; j < out.depth; ++j)
        for (int i = 0; i < out.width; ++i)
            out.heights[static_cast<std::size_t>(j) * out.width + i] =
                static_cast<float>(map->getHeightFromGrid(i - halfX, j - halfZ)) * scale.y;
    const std::size_t squares = static_cast<std::size_t>(out.width - 1) * (out.depth - 1);
    out.materials.resize(squares);
    out.water.resize(squares);
    bool flat = true;
    for (int j = 0; j < out.depth - 1; ++j)
        for (int i = 0; i < out.width - 1; ++i)
        {
            const std::size_t square = static_cast<std::size_t>(j) * (out.width - 1) + i;
            out.materials[square] = static_cast<const world::Heightmap*>(map)->getPaintedMaterial(i - halfX, j - halfZ);
            out.water[square] = map->getWaterLevelInWorldCoords(out.originX + (i + 0.5f) * scale.x,
                                                                out.originZ + (j + 0.5f) * scale.z);
            flat = flat && out.water[square] == out.water[0];
        }
    if (flat)
        out.water.resize(1);
}

// Same level, same list, whatever order the objects were made in.
bool comesFirst(const NavmeshSolid& a, const NavmeshSolid& b)
{
    if (a.name != b.name)
        return a.name < b.name;
    const int places = std::memcmp(a.place, b.place, sizeof(a.place));
    return places ? places < 0 : a.part < b.part;
}

// By first use, for the same reason.
void numberShapes(NavmeshLevel& level)
{
    std::vector<int> rank(level.shapes.size(), -1);
    std::vector<NavmeshShape> shapes;
    for (std::size_t i = 0; i < level.solids.size(); ++i)
        for (int who = 0; who < 2; ++who)
        {
            int& shape = who ? level.solids[i].vehicle : level.solids[i].soldier;
            if (shape < 0)
                continue;
            if (rank[shape] < 0)
            {
                rank[shape] = static_cast<int>(shapes.size());
                shapes.push_back(NavmeshShape());
                std::swap(shapes.back(), level.shapes[shape]);
            }
            shape = rank[shape];
        }
    level.shapes.swap(shapes);
}

// 0 on land, above that at sea or in the air, -1 for what stays where it is.
int travels(const std::string& name)
{
    world::IObjectTemplate* const vehicle = world::objectTemplateManager->getTemplate(name);
    if (!vehicle)
        return -1;
    const world::IPlayerControlObjectTemplate* const driven = static_cast<const world::IPlayerControlObjectTemplate*>(
        vehicle->queryInterface(world::IID_IPlayerControlObjectTemplate));
    const world::ISimpleObjectTemplate* const body = static_cast<const world::ISimpleObjectTemplate*>(
        vehicle->queryInterface(world::IID_ISimpleObjectTemplate));
    return driven && body && body->getHasMobilePhysics() ? static_cast<int>(driven->getVehicleCategory()) : -1;
}

std::string setting(const char* name)
{
    return settings->stringGet(std::string(name), std::string());
}

// The mesh lies with those of the original game; what is told about it, and a mesh made before 29/12/2026, with the level's AI files.
const char* const kMeshes = "AIPathFinding";

std::string ofLevel(const char* name, const char* folder = "AI")
{
    std::string path = setting("GLGameLevelPath");
    path.erase(path.find_last_not_of("/\\") + 1);
    return path + "/" + folder + "/" + name;
}

// Where a file of the level lies when it is in none of its archives.
std::string besideLevel(const char* name, const char* folder = "AI")
{
    std::string path = ofLevel(name, folder), file;     // Levels/<level>/<folder>/<name>, with or without the mod's folder
    std::replace(path.begin(), path.end(), '\\', '/');
    const auto isWhole = [](const std::string& one) { return one.find(':') != std::string::npos || one[0] == '/' || one[0] == '@'; };
    if (!isWhole(path) && lower(path).compare(0, 5, "mods/") != 0)
    {
        std::string mod = setting("GSModDirectory");
        mod.erase(mod.find_last_not_of("/\\") + 1);
        path = (mod.empty() ? std::string("mods/bf2") : mod) + "/" + path;
    }
    io::fileManager->getWritePath(isWhole(path) ? path : "@ROOT@/" + path, file);
    return file;
}

const unsigned int kLargest = 2000000000u;          // bytes of a file: an archive may claim any size

// From the disk, not from an archive.
bool readLoose(const std::string& file, std::vector<unsigned char>& out)
{
    io::IFileSystem* const files = io::fileManager->getBaseSystem();
    io::FileInfo info;
    if (!files->fileExists(file) || !files->getFileInfo(file, info) || !info.size || info.size > kLargest)
        return false;
    out.resize(info.size);
    unsigned int read = 0;
    return files->readFile(file, &out[0], info.size, read) && read == info.size;
}

bool readWhole(const std::string& path, std::vector<unsigned char>& out)
{
    io::FileInfo info;
    if (!io::fileManager->fileExists(path) || !io::fileManager->getFileInfo(path, info) || !info.size || info.size > kLargest)
        return false;
    out.resize(info.size);
    unsigned int read = 0;
    return io::fileManager->readFile(path, &out[0], info.size, read) && read == info.size;
}

std::string pathOf(const std::string& folder, const std::string& name)
{
    if (!folder.empty())
        return folder + "/" + name;
    std::string mod = setting("GSModDirectory");
    mod.erase(mod.find_last_not_of("/\\") + 1);
    mod.erase(0, mod.find_last_of("/\\") + 1);
    return "@HOME@/mods/" + (mod.empty() ? std::string("bf2") : mod) + "/cache/navmesh/" + name;
}

} // namespace

void BFNavmeshWorld::level(NavmeshLevel& out)
{
    out = NavmeshLevel();
    m_scenery.clear();
    m_others.clear();
    m_vehicles.clear();
    m_suppliers.clear();
    m_supplies.clear();
    m_seen = 0;
    m_shapes.clear();
    Shapes known;
    std::string map = setting("GSLoadLevel");
    map.erase(map.find_last_not_of("/\\") + 1);
    out.map = lower(map.substr(map.find_last_of("/\\") + 1));
    m_map = out.map;

    world::IHeightmapCluster* const cluster = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    if (!cluster || !cluster->getPrimaryHeightmap())
        return;
    const Objects& objects = world::objectManager->getAllObjectsFromGrid();
    bakeWater(cluster->getPrimaryHeightmap(), objects);
    groundOf(cluster->getPrimaryHeightmap(), out.ground);
    for (Objects::const_iterator it = objects.begin(); it != objects.end(); ++it)
    {
        if (without && it->first == without)
            continue;
        laddersOf(it->second, out.ladders);
        if (!isSolid(it->second) || canMove(it->second)
            || it->second->getTemplate()->getClassID() == world::CID_ControlPointTemplate)
            continue;
        m_scenery.push_back(it->first);
        partsOf(it->second, it->first, out.shapes, known, out.solids);
    }
    std::sort(out.solids.begin(), out.solids.end(), comesFirst);
    numberShapes(out);

    // Every material there is, not those of the scenery alone: what the layer puts on the ground comes later, with its own.
    world::MaterialManager* const materials = static_cast<world::MaterialManager*>(world::materialManager);
    const std::map<unsigned int, world::Material*>& all = materials->getMaterialMap();
    unsigned int count = std::max(256u, all.empty() ? 0u : std::min(all.rbegin()->first, 0xFFFFu) + 1u);
    for (std::size_t i = 0; i < out.shapes.size(); ++i)
        for (std::size_t j = 0; j < out.shapes[i].materials.size(); ++j)
            count = std::max(count, out.shapes[i].materials[j] + 1u);
    out.friction.resize(count);
    for (unsigned int i = 0; i < count; ++i)
        out.friction[i] = materials->getFrictionForMaterial(i);
}

// Numbers only go up: what is new since the last call comes after the last one seen.
void BFNavmeshWorld::newcomers()
{
    const Objects& objects = world::objectManager->getAllRegisteredObjects();
    for (Objects::const_iterator it = objects.upper_bound(m_seen); it != objects.end(); ++it)
    {
        m_seen = it->first;
        if (it->second->getTemplate() && it->second->getTemplate()->getClassID() == world::CID_SupplyObjectTemplate)
            m_suppliers.push_back(it->first);
        if (!mayBeSolid(it->second) || std::binary_search(m_scenery.begin(), m_scenery.end(), it->first))
            continue;
        m_others.push_back(it->first);
        NavmeshVehicle vehicle;
        if (!Layout::parent(it->second) && canMove(it->second) && it->second->queryInterface(world::IID_IPlayerControlObject)
            && buildOf(it->second, vehicle))
        {
            vehicle.name = it->second->getTemplate()->getName();
            vehicle.navmesh = saidOf(it->second);
            m_vehicles.push_back(vehicle);
        }
    }
}

std::string BFNavmeshWorld::saidOf(world::IObject* object)
{
    const world::SimpleObjectTemplate* const simple = static_cast<const world::SimpleObjectTemplate*>(
        const_cast<world::IObjectTemplate*>(object->getTemplate())->queryImplementation(world::CID_SimpleObjectTemplate));
    AITemplate* const said = simple && !simple->m_aiTemplate.empty() && AITemplateManager::m_instance
                                 ? AITemplateManager::m_instance->getTemplate(simple->m_aiTemplate) : 0;
    return said && said->isMobile() ? static_cast<const AITemplateMobile*>(said->m_plugIns[3])->m_navmesh : std::string();
}

const std::vector<NavmeshVehicle>& BFNavmeshWorld::vehicles()
{
    newcomers();
    const Objects& objects = world::objectManager->getAllRegisteredObjects();
    std::size_t kept = 0;
    for (std::size_t i = 0; i < m_vehicles.size(); ++i)
    {
        const Objects::const_iterator it = objects.find(m_vehicles[i].object);
        const world::IPhysicsNode* const node =
            it == objects.end() ? 0 : static_cast<const world::IPhysicsNode*>(Layout::physicsNode(it->second));
        if (!node)
            continue;
        NavmeshVehicle& one = m_vehicles[kept++] = m_vehicles[i];
        const Mat4& place = it->second->getAbsoluteTransformation();
        one.right = *reinterpret_cast<const Vec3*>(&place.m[0]);
        one.forward = *reinterpret_cast<const Vec3*>(&place.m[8]);
        one.at = *reinterpret_cast<const Vec3*>(&place.m[12]);
        one.speed = node->getLinearIntegrationVelocity();
        one.yaw = node->getRotationalSpeed().y;
        one.mass = node->getMass();
        world::IArmorGLComp* const armour = armourOf(it->second);
        one.wreck = armour && armour->getStatus() > 0;
        const world::IPlayerControlObject* const seat =
            static_cast<const world::IPlayerControlObject*>(it->second->queryInterface(world::IID_IPlayerControlObject));
        const world::IPlayer* const player = seat && seat->isOccupied() ? seat->getOccupingPlayer() : 0;
        one.driver = player ? player->getId() : -1;
        one.byHand = player && !player->getIsAIPlayer();
    }
    m_vehicles.resize(kept);
    return m_vehicles;
}

const std::vector<NavmeshSupply>& BFNavmeshWorld::supplies()
{
    newcomers();
    const Objects& objects = world::objectManager->getAllRegisteredObjects();
    m_supplies.clear();
    std::size_t kept = 0;
    for (std::size_t i = 0; i < m_suppliers.size(); ++i)
    {
        const Objects::const_iterator it = objects.find(m_suppliers[i]);
        if (it == objects.end() || it->second->getTemplate()->getClassID() != world::CID_SupplyObjectTemplate)
            continue;
        m_suppliers[kept++] = m_suppliers[i];
        world::SupplyObject* const one = static_cast<world::SupplyObject*>(it->second);
        world::IObject* root = it->second;
        while (Layout::parent(root))
            root = Layout::parent(root);
        const world::IPhysicsNode* const node = static_cast<const world::IPhysicsNode*>(Layout::physicsNode(root));
        const Vec3 speed = node ? node->getLinearIntegrationVelocity() : Vec3();
        world::IArmorGLComp* const armour = armourOf(root);
        if (armour && armour->getStatus() > 0)
            continue;                           // a wreck gives nothing
        NavmeshSupply supply;
        supply.object = it->first;
        supply.name = root->getTemplate()->getName();
        supply.at = it->second->getAbsolutePosition();
        supply.radius = one->getSupplyRadius();
        supply.speed = std::sqrt(speed.x * speed.x + speed.y * speed.y + speed.z * speed.z);
        supply.side = one->getSupplyTeam();
        supply.ammo = one->hasAmmoAbility() && !one->hasEmptyAmmoStorage();
        supply.heal = one->hasHealAbility() && !one->hasEmptyHealStorage();
        supply.soldiers = one->getWorkOnSoldiers();
        m_supplies.push_back(supply);
    }
    m_suppliers.resize(kept);
    return m_supplies;
}

void BFNavmeshWorld::posed(std::vector<NavmeshShape>& shapes, std::vector<NavmeshSolid>& out)
{
    out.clear();
    newcomers();
    const Objects& objects = world::objectManager->getAllRegisteredObjects();
    std::size_t kept = 0;
    for (std::size_t i = 0; i < m_others.size(); ++i)
    {
        const Objects::const_iterator it = objects.find(m_others[i]);
        if (it == objects.end() || Layout::parent(it->second))          // gone, or a part of another
            continue;
        m_others[kept++] = m_others[i];
        if (!(Layout::flags(it->second) & 0x400u) || !isSolid(it->second))
            continue;
        bool driven;
        const NavmeshKind kind = kindOf(it->second, driven);
        const std::size_t first = out.size();
        if (kind != KindScenery)
            partsOf(it->second, it->first, shapes, m_shapes, out);
        for (std::size_t j = first; j < out.size(); ++j)
        {
            out[j].kind = static_cast<unsigned char>(kind);
            out[j].driven = driven;
        }
    }
    m_others.resize(kept);
}

void BFNavmeshWorld::marks(std::vector<NavmeshMark>& out)
{
    out.clear();
    if (!gameLogic)
        return;
    NavmeshMark mark;
    const std::map<unsigned int, world::IObject*>& flags = *gameLogic->getControlPointMap();
    for (std::map<unsigned int, world::IObject*>::const_iterator it = flags.begin(); it != flags.end(); ++it)
    {
        world::IControlPointTemplate* const kind = static_cast<world::IControlPointTemplate*>(
            it->second->getTemplate()->queryInterface(world::IID_IControlPointTemplate));
        mark.kind = NavmeshMark::Flag;
        mark.name = it->second->getTemplate()->getName().c_str();
        mark.at = it->second->getAbsolutePosition();
        mark.group = static_cast<int>(it->first);
        mark.radius = 10.0f;
        mark.above = mark.onFoot = mark.forBots = mark.boards = false;
        if (kind)
        {
            const Vec3 offset = kind->getRadiusOffset();
            mark.at.x += offset.x;
            mark.at.y += offset.y;
            mark.at.z += offset.z;
            mark.radius = kind->getRadius();
            mark.above = kind->getIsHemisphere();
            mark.onFoot = kind->getForSoldierOnly();
        }
        out.push_back(mark);
    }
    mark.radius = 0.0f;
    mark.above = mark.onFoot = false;
    const std::map<int, ISpawnGroup*>& groups = static_cast<SpawnManager*>(spawnManager)->getSpawnGroups();
    for (std::map<int, ISpawnGroup*>::const_iterator it = groups.begin(); it != groups.end(); ++it)
    {
        const std::vector<ISpawnPoint*>& points = it->second->getSpawnPoints();
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const world::IObject* const object = static_cast<const world::IObject*>(points[i]->queryInterface(world::IID_IObject));
            if (!object || points[i]->getOnlyForHuman() || it->second->getOnlyForHuman())
                continue;
            mark.kind = NavmeshMark::Spawn;
            mark.name = object->getTemplate()->getName().c_str();
            mark.at = object->getAbsolutePosition();
            mark.group = static_cast<int>(it->second->getControlPointId());
            mark.forBots = points[i]->getOnlyForAI();
            mark.boards = points[i]->getAIEnterOnSpawn() || points[i]->getEnterOnSpawn();
            out.push_back(mark);
        }
    }
    const bool isGrouped = !out.empty() && out.back().kind == NavmeshMark::Spawn;
    const Objects& objects = world::objectManager->getAllObjectsFromGrid();
    for (Objects::const_iterator it = objects.begin(); it != objects.end(); ++it)
    {
        // The editor's spawn points stand in the level, but no round has put them in their groups.
        ISpawnPoint* const point = isGrouped ? 0 : static_cast<ISpawnPoint*>(it->second->queryInterface(IID_ISpawnPoint));
        if (point && !point->getOnlyForHuman())
        {
            mark.kind = NavmeshMark::Spawn;
            mark.name = it->second->getTemplate()->getName().c_str();
            mark.at = it->second->getAbsolutePosition();
            mark.group = point->getSpawnGroupId();
            mark.forBots = point->getOnlyForAI();
            mark.boards = point->getAIEnterOnSpawn() || point->getEnterOnSpawn();
            out.push_back(mark);
        }
        if (it->second->getTemplate()->getClassID() != world::CID_ObjectSpawnerTemplate)
            continue;
        const world::ObjectSpawnerTemplate* const kind =
            static_cast<const world::ObjectSpawnerTemplate*>(it->second->getTemplate());
        mark.name.clear();
        std::string craft;
        for (unsigned int slot = 0; slot < 3; ++slot)
        {
            const std::string name = kind->getObjectTemplate(slot);
            const int where = travels(name);
            if (where == 0)
                mark.name += (mark.name.empty() ? "" : " or ") + name;
            else if (where > 0)
                craft = name;
        }
        if (mark.name.empty() && craft.empty())
            continue;
        mark.forBots = mark.boards = false;
        mark.at = it->second->getAbsolutePosition();
        world::IObjectSpawner* const spawner =
            static_cast<world::IObjectSpawner*>(it->second->queryInterface(world::IID_IObjectSpawner));
        mark.group = spawner ? spawner->getControlPointId() : 0;
        mark.kind = NavmeshMark::Vehicle;
        if (!mark.name.empty())
            out.push_back(mark);
        mark.kind = NavmeshMark::Craft;
        mark.name = craft;
        if (!craft.empty())
            out.push_back(mark);
    }
}

void BFNavmeshWorld::limits(std::vector<NavmeshLimit>& out)
{
    out.clear();
    const CombatAreaManager* const manager = CombatAreaManager::getInstance();
    if (!manager || !manager->m_useCombatAreas)
        return;
    for (std::size_t i = 0; i < manager->m_areas.size(); ++i)
    {
        const CombatArea* const area = manager->m_areas[i];
        NavmeshLimit limit;
        limit.excludes = area->m_isExclusion;
        limit.ground = area->m_team == 0 && (area->m_vehicleCategory == 0 || area->m_vehicleCategory == 4);
        if (area->m_isPolygon)
            limit.corners = area->m_points;
        else
        {
            const Vec2 corners[4] = {{area->m_minX, area->m_minZ}, {area->m_minX, area->m_maxZ},
                                     {area->m_maxX, area->m_maxZ}, {area->m_maxX, area->m_minZ}};
            limit.corners.assign(corners, corners + 4);
        }
        out.push_back(limit);
    }
}

bool BFNavmeshWorld::readFile(const std::string& folder, const std::string& name, std::vector<unsigned char>& out)
{
    return readWhole(pathOf(folder, name), out);
}

bool BFNavmeshWorld::writeFile(const std::string& folder, const std::string& name, const void* data, unsigned int size)
{
    return io::fileManager->writeFile(pathOf(folder, name), data, size, true);     // in place of the one that is there
}

bool BFNavmeshWorld::runLevelFile()
{
    const std::string file = ofLevel("Navmesh.ai"), none;
    if (!io::fileManager->fileExists(file))
        return false;
    std::string out;
    io::mainConsole->run(file, none, none, none, none, none, none, none, none, out);
    return true;
}

bool BFNavmeshWorld::readLevelMesh(std::vector<unsigned char>& out)
{
    // The one beside the archives first, unlike every other file: it has been made since.
    io::IFileSystem* const files = io::fileManager->getBaseSystem();
    std::string file = ofLevel("Navmesh.bin", kMeshes), loose = besideLevel("Navmesh.bin", kMeshes);
    if (!files->fileExists(loose))
        loose = besideLevel("Navmesh.bin");
    const bool isLoose = files->fileExists(loose);
    if (!isLoose && !io::fileManager->fileExists(file))
        file = ofLevel("Navmesh.bin");
    if (!isLoose && !io::fileManager->fileExists(file))
        return false;
    m_owns.insert(m_map);
    if (!(isLoose ? readLoose(loose, out) : readWhole(file, out)))
        out.clear();
    return true;
}

bool BFNavmeshWorld::writeLevelMesh(const std::vector<unsigned char>& bytes, std::string& note)
{
    io::IFileSystem* const files = io::fileManager->getBaseSystem();
    const std::string file = besideLevel("Navmesh.bin", kMeshes), fresh = file + ".new";
    const bool isPacked = !files->fileExists(file) && (io::fileManager->fileExists(ofLevel("Navmesh.bin", kMeshes)) || io::fileManager->fileExists(ofLevel("Navmesh.bin")));
    if (bytes.size() > kLargest)
    {
        note = "it is too large for a file, " + std::to_string(bytes.size() >> 20) + " MB: setNavmesh Layers with fewer bodies makes it smaller";
        return false;
    }
    std::vector<unsigned char> back;
    if (!files->writeFile(fresh, &bytes[0], static_cast<unsigned int>(bytes.size()), true) || !readLoose(fresh, back) || back != bytes)
    {
        files->deleteFile(fresh);
        note = "it cannot be written to " + file + " (no room left, or no right to)";
        return false;
    }
    std::string kept;
    if (files->fileExists(file))
    {
        const std::time_t now = std::time(0);
        char when[32];
        std::strftime(when, sizeof(when), ".%Y%m%d-%H%M%S.bak", std::localtime(&now));
        kept = file + when;
        if (!files->moveFile(file, kept))
        {
            files->deleteFile(fresh);
            note = "the one that is there cannot be put aside: is a game or an editor open on this level?";
            return false;
        }
    }
    if (!files->moveFile(fresh, file))
    {
        if (!kept.empty())
            files->moveFile(kept, file);
        note = "it cannot be put in its place, " + file;
        return false;
    }
    if (!kept.empty())
        note = "the one before is kept as " + kept.substr(kept.find_last_of("/\\") + 1);
    else if (isPacked)
        note = "the level has another in its archive: the one beside it is the one that counts";
    return true;
}

void BFNavmeshWorld::breathe()
{
    if (loadStat)
        loadStat->executeLoadCallback();
}

bool BFNavmeshWorld::isPreparing() const { return m_preparing || navmesh::isChild(); }

bool BFNavmeshWorld::makesMeshes() const { return navmesh::isChosen(); }

bool BFNavmeshWorld::isNamed() const
{
    return navmesh::isChild() ? navmesh::isNamed() : m_named.count(m_map) && !m_prepared.count(m_map);
}

void BFNavmeshWorld::progress(int done, int count)
{
    navmesh::progress(done, count);
#if !DEDICATED
    loadtimeline::working("Navmesh", done, count);
#endif
}

void BFNavmeshWorld::prepared(const NavmeshPrepared& result)
{
    m_prepared.insert(m_map);
    navmesh::finish(result);
}

int BFNavmeshWorld::prepareRotation(const std::vector<std::string>& named)
{
    if (m_preparing || !gameLogic || !gameLogic->isServer())
        return 0;
    m_left.clear();
    m_named.clear();
    for (std::size_t i = 0; i < named.size(); ++i)
        m_named.insert(lower(named[i]));
    int first = -1;
    std::set<std::string> known = m_prepared;
    if (m_named.empty())
        known.insert(m_owns.begin(), m_owns.end());
    for (int i = 0; i < mapList->getMapCount(); ++i)
    {
        const MapList::Entry* const entry = mapList->getEntry(i);
        if (!entry || lower(entry->gameMode) != "gpm_coop")
            continue;                           // bots play nothing else
        first = first < 0 ? i : first;
        if (!m_named.empty() && !m_named.count(lower(entry->name)))
            continue;
        if (known.insert(lower(entry->name)).second)
            m_left.push_back(i);                // a level has one mesh for all its sizes
    }
    if (m_left.empty())
        return first < 0 ? -1 : 0;
    const int count = static_cast<int>(m_left.size());
    if (m_left.back() != first)
        m_left.push_back(first);                // and there the game begins
    std::reverse(m_left.begin(), m_left.end());
    m_preparing = true;
    m_endDelay = serverSettings->m_endDelay;
    m_endOfRoundDelay = serverSettings->m_endOfRoundDelay;
    m_roundsPerMap = serverSettings->m_roundsPerMap;
    serverSettings->m_endDelay = serverSettings->m_endOfRoundDelay = 0;
    serverSettings->m_roundsPerMap = 1;         // with -1 the server would stay on the level it is on
    goOn();
    return count;
}

bool BFNavmeshWorld::goOn()
{
    if (!m_preparing)
        return false;
    if (m_left.empty())
    {
        m_preparing = false;
        serverSettings->m_endDelay = m_endDelay;
        serverSettings->m_endOfRoundDelay = m_endOfRoundDelay;
        serverSettings->m_roundsPerMap = m_roundsPerMap;
        return false;
    }
    gameLogic->setNextLevel(m_left.back());
    gameLogic->runNextLevel();                  // ends the round; the server changes level by itself
    m_left.pop_back();
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
