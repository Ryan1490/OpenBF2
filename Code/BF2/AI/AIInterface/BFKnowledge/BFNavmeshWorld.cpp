// [CHOSEN, not recovered] docs/navmesh.md.

#include "BFNavmeshWorld.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

#include "../../../Core/Ids.h"
#include "../../../Core/LoadStat.h"
#include "../../../Core/SettingsRepostitory.h"
#include "../../../Game/GameLogic/CombatArea.h"
#include "../../../Game/GameLogic/CombatAreaManager.h"
#include "../../../Game/GameLogic/SpawnSystem/SpawnGroup.h"
#include "../../../Game/GameLogic/SpawnSystem/SpawnManager.h"
#include "../../../Game/GameServer/ServerSettings.h"
#include "../../../Game/IGameLogic.h"
#include "../../../Game/MapList.h"
#include "../../../Game/Objects/Base/SimpleObjectTemplate.h"
#include "../../../Game/Objects/IControlPointTemplate.h"
#include "../../../Game/Objects/IObject.h"
#include "../../../Game/Objects/IObjectSpawner.h"
#include "../../../Game/Objects/IObjectTemplate.h"
#include "../../../Game/Objects/IPlayerControlObjectTemplate.h"
#include "../../../Game/Objects/ISpawnPoint.h"
#include "../../../Game/Objects/ObjectLayoutAccess.h"
#include "../../../Game/Objects/ObjectSpawnerTemplate.h"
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

bool drivesOnLand(const std::string& name)
{
    world::IObjectTemplate* const vehicle = world::objectTemplateManager->getTemplate(name);
    if (!vehicle)
        return false;
    const world::IPlayerControlObjectTemplate* const driven = static_cast<const world::IPlayerControlObjectTemplate*>(
        vehicle->queryInterface(world::IID_IPlayerControlObjectTemplate));
    const world::ISimpleObjectTemplate* const body = static_cast<const world::ISimpleObjectTemplate*>(
        vehicle->queryInterface(world::IID_ISimpleObjectTemplate));
    return driven && driven->getVehicleCategory() == 0 && body && body->getHasMobilePhysics();
}

std::string setting(const char* name)
{
    return settings->stringGet(std::string(name), std::string());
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
    m_seen = 0;
    m_shapes.clear();
    Shapes known;
    std::string map = setting("GSLoadLevel");
    map.erase(map.find_last_not_of("/\\") + 1);
    out.map = lower(map.substr(map.find_last_of("/\\") + 1));
    m_loaded.insert(out.map);

    world::IHeightmapCluster* const cluster = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    if (!cluster || !cluster->getPrimaryHeightmap())
        return;
    const Objects& objects = world::objectManager->getAllObjectsFromGrid();
    bakeWater(cluster->getPrimaryHeightmap(), objects);
    groundOf(cluster->getPrimaryHeightmap(), out.ground);
    for (Objects::const_iterator it = objects.begin(); it != objects.end(); ++it)
    {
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

void BFNavmeshWorld::posed(std::vector<NavmeshShape>& shapes, std::vector<NavmeshSolid>& out)
{
    out.clear();
    // Numbers only go up: what is new since the last call comes after the last one seen.
    const Objects& objects = world::objectManager->getAllRegisteredObjects();
    for (Objects::const_iterator it = objects.upper_bound(m_seen); it != objects.end(); ++it)
    {
        m_seen = it->first;
        if (mayBeSolid(it->second) && !std::binary_search(m_scenery.begin(), m_scenery.end(), it->first))
            m_others.push_back(it->first);
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < m_others.size(); ++i)
    {
        const Objects::const_iterator it = objects.find(m_others[i]);
        if (it == objects.end() || Layout::parent(it->second))          // gone, or a part of another
            continue;
        m_others[kept++] = m_others[i];
        if ((Layout::flags(it->second) & 0x400u) && isSolid(it->second) && !canMove(it->second))
            partsOf(it->second, it->first, shapes, m_shapes, out);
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
        mark.above = mark.onFoot = false;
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
            if (!object || points[i]->getOnlyForHuman())
                continue;
            mark.kind = NavmeshMark::Spawn;
            mark.name = object->getTemplate()->getName().c_str();
            mark.at = object->getAbsolutePosition();
            mark.group = static_cast<int>(it->second->getControlPointId());
            out.push_back(mark);
        }
    }
    const Objects& objects = world::objectManager->getAllObjectsFromGrid();
    for (Objects::const_iterator it = objects.begin(); it != objects.end(); ++it)
    {
        if (it->second->getTemplate()->getClassID() != world::CID_ObjectSpawnerTemplate)
            continue;
        const world::ObjectSpawnerTemplate* const kind =
            static_cast<const world::ObjectSpawnerTemplate*>(it->second->getTemplate());
        mark.name.clear();
        for (unsigned int slot = 0; slot < 3; ++slot)
        {
            const std::string name = kind->getObjectTemplate(slot);
            if (drivesOnLand(name))
                mark.name += (mark.name.empty() ? "" : " or ") + name;
        }
        if (mark.name.empty())
            continue;
        mark.kind = NavmeshMark::Vehicle;
        mark.at = it->second->getAbsolutePosition();
        world::IObjectSpawner* const spawner =
            static_cast<world::IObjectSpawner*>(it->second->queryInterface(world::IID_IObjectSpawner));
        mark.group = spawner ? spawner->getControlPointId() : 0;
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
    const std::string path = pathOf(folder, name);
    io::FileInfo info;
    if (!io::fileManager->fileExists(path) || !io::fileManager->getFileInfo(path, info) || !info.size)
        return false;
    out.resize(info.size);
    unsigned int read = 0;
    return io::fileManager->readFile(path, &out[0], info.size, read) && read == info.size;
}

bool BFNavmeshWorld::writeFile(const std::string& folder, const std::string& name, const void* data, unsigned int size)
{
    return io::fileManager->writeFile(pathOf(folder, name), data, size, true);     // in place of the one that is there
}

bool BFNavmeshWorld::runLevelFile()
{
    const std::string file = setting("GLGameLevelPath") + "/AI/Navmesh.ai", none;
    if (!io::fileManager->fileExists(file))
        return false;
    std::string out;
    io::mainConsole->run(file, none, none, none, none, none, none, none, none, out);
    return true;
}

void BFNavmeshWorld::breathe()
{
    if (loadStat)
        loadStat->executeLoadCallback();
}

int BFNavmeshWorld::prepareRotation()
{
    if (m_preparing || !gameLogic || !gameLogic->isServer())
        return 0;
    m_left.clear();
    int first = -1;
    std::set<std::string> known = m_loaded;
    for (int i = 0; i < mapList->getMapCount(); ++i)
    {
        const MapList::Entry* const entry = mapList->getEntry(i);
        if (!entry || lower(entry->gameMode) != "gpm_coop")
            continue;                           // bots play nothing else
        first = first < 0 ? i : first;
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
