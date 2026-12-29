// [CHOSEN, not recovered] See LevelFaces.h and docs/lamps.md.
#include "LevelFaces.h"

#if !DEDICATED

#include "../IGameLogic.h"
#include "../Objects/IObject.h"
#include "../Smoke/SmokeWalls.h"
#include "../../Core/WeakPtr.h"
#include "../../Math/Vec3.h"
#include "../../Physics/Heightmap.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Physics/Material.h"
#include "../../Physics/MaterialManager.h"
#include "../../RendMisc/LampViews.h"
#include "../../Scene/Object/ObjectManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace world {
extern IBase* heightmapCluster;         // Core/Globals.cpp, as the next one
extern IBase* materialManager;
}
namespace lamps {
namespace levelfaces {

namespace {

const double kStep = 0.5;               // milliseconds with each picture
const float  kGround = 4.0f;            // metres between two corners of the ground
const float  kLooks = 3.0f;             // seconds until it is seen whether something has come or gone

// What a material throws back, by a word in its name. The first one is for all others, the last one for water.
struct Look { const char* word; float colour[3]; };
const Look kColours[] = {
    { "", { 0.42f, 0.40f, 0.37f } }, { "concrete", { 0.45f, 0.44f, 0.42f } }, { "brick", { 0.42f, 0.27f, 0.20f } }, { "stone", { 0.42f, 0.39f, 0.34f } }, { "rock", { 0.38f, 0.35f, 0.31f } },
    { "plaster", { 0.60f, 0.57f, 0.50f } }, { "wood", { 0.34f, 0.25f, 0.16f } }, { "metal", { 0.35f, 0.36f, 0.37f } }, { "steel", { 0.35f, 0.36f, 0.37f } }, { "sand", { 0.55f, 0.47f, 0.34f } },
    { "dirt", { 0.36f, 0.29f, 0.20f } }, { "mud", { 0.27f, 0.21f, 0.14f } }, { "grass", { 0.25f, 0.29f, 0.13f } }, { "asphalt", { 0.18f, 0.18f, 0.18f } }, { "tarmac", { 0.18f, 0.18f, 0.18f } },
    { "road", { 0.24f, 0.23f, 0.21f } }, { "cloth", { 0.42f, 0.38f, 0.30f } }, { "canvas", { 0.42f, 0.38f, 0.30f } }, { "tile", { 0.50f, 0.40f, 0.32f } },
    { "snow", { 0.80f, 0.82f, 0.85f } } };
const float kWater[3] = { 0.05f, 0.08f, 0.09f };
const unsigned char kThrough = 253;     // of kinds: light goes through
const char* const   kSeenThrough[] = { "glass", "wire", "leaves", "penetrable_grass", "invisible" };

struct Work
{
    bool  going = false, ground = false;
    float middle[3] = {}, metres = 0.0f;
    std::vector<WeakPtr<world::IObject> > objects;
    std::size_t at = 0;
    unsigned    seen = 0;               // of the objects: which they are
    std::vector<Vec3>          corners;
    std::vector<unsigned int>  materials;
    std::vector<unsigned char> kinds;
};
Work     s_work;                        // in the making
Work     s_done;                        // what the renderer has
unsigned s_number = 0;
std::map<unsigned int, bool>          s_known;
std::map<unsigned int, unsigned char> s_colours;
std::chrono::steady_clock::time_point s_looked;

unsigned char kindOf(unsigned int material)
{
    const std::map<unsigned int, unsigned char>::const_iterator found = s_colours.find(material);
    if (found != s_colours.end())
        return found->second;
    world::Material* const is = world::materialManager ? static_cast<world::MaterialManager*>(world::materialManager)->getMaterialPtr(material) : 0;
    std::string name = is ? is->getName() : std::string();
    std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    unsigned char kind = 0;
    for (const char* const word : kSeenThrough)
        if (name.find(word) != std::string::npos) return s_colours[material] = kThrough;
    for (std::size_t i = 1; i < sizeof(kColours) / sizeof(kColours[0]); ++i)
        if (name.find(kColours[i].word) != std::string::npos) { kind = static_cast<unsigned char>(i); break; }
    return s_colours[material] = kind;
}

// The ones that stand still, and a number that is another one when one of them has come or gone.
unsigned objectsAbout(const float* middle, float metres, std::vector<world::IObject*>& objects)
{
    objects.clear();
    std::vector<world::IObject*> all;
    if (world::objectManager)
        world::objectManager->getObjectsFromGrid(Vec3{ middle[0], middle[1], middle[2] }, 1.42f * metres, all, 0);
    unsigned seen = 0;
    for (world::IObject* const object : all)
        if (world::smoke::standsStill(object))
        {
            objects.push_back(object);
            seen += static_cast<unsigned>(reinterpret_cast<std::size_t>(object) >> 4) * 2654435761u;       // in whatever order they come
        }
    return seen;
}

void begin(const LevelFacesAsk& ask)
{
    std::vector<world::IObject*> objects;
    s_work.corners.clear();
    s_work.materials.clear();
    s_work.kinds.clear();
    s_work.objects.clear();
    std::memcpy(s_work.middle, ask.middle, sizeof(s_work.middle));
    s_work.metres = ask.metres;
    s_work.seen = objectsAbout(ask.middle, ask.metres, objects);
    for (world::IObject* const object : objects) s_work.objects.push_back(object->getWeakPtr());
    s_work.at = 0;
    s_work.ground = false;
    s_work.going = true;
}

void face(const Vec3& a, const Vec3& b, const Vec3& c, unsigned char kind)
{
    s_work.corners.push_back(a);
    s_work.corners.push_back(b);
    s_work.corners.push_back(c);
    s_work.kinds.push_back(kind);
}

void addGround()
{
    world::IHeightmapCluster* const cluster = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    world::IHeightmap* const        map = cluster ? cluster->getPrimaryHeightmap() : 0;
    if (!map)
        return;
    int width, depth, x, z;
    map->getSize(width, depth);
    map->getPos(x, z);
    const Vec3& scale = map->getScale();
    const int   halfX = width / 2, halfZ = depth / 2, step = (std::max)(static_cast<int>(kGround / (std::max)(scale.x, 0.1f) + 0.5f), 1);
    const float originX = static_cast<float>(x) - halfX * scale.x, originZ = static_cast<float>(z) - halfZ * scale.z, m = s_work.metres;
    const float* const middle = s_work.middle;
    const auto  clamped = [step](float value, int most) { return (std::min)((std::max)(static_cast<int>(value), 0), most) / step; };
    const int   fromI = clamped((middle[0] - m - originX) / scale.x, width - 1), toI = clamped((middle[0] + m - originX) / scale.x, width - 1);
    const int   fromJ = clamped((middle[2] - m - originZ) / scale.z, depth - 1), toJ = clamped((middle[2] + m - originZ) / scale.z, depth - 1);
    const auto  point = [&](int i, int j) {
        const Vec3 at = { originX + i * step * scale.x, static_cast<float>(map->getHeightFromGrid(i * step - halfX, j * step - halfZ)) * scale.y, originZ + j * step * scale.z };
        return at;
    };
    for (int j = fromJ; j < toJ; ++j)
        for (int i = fromI; i < toI; ++i)
        {
            const Vec3 a = point(i, j), b = point(i + 1, j), c = point(i + 1, j + 1), d = point(i, j + 1);
            face(a, c, b, LevelFacesAsk::Ground);       // they look up, as those of a house look out of it
            face(a, d, c, LevelFacesAsk::Ground);
        }
    const float water = map->getWaterLevelInWorldCoords(middle[0], middle[2]);
    if (water > middle[1] - m && water < middle[1] + m)
    {
        const Vec3 a = { middle[0] - m, water, middle[2] - m }, b = { middle[0] + m, water, middle[2] - m }, c = { middle[0] + m, water, middle[2] + m }, d = { middle[0] - m, water, middle[2] + m };
        face(a, c, b, LevelFacesAsk::Water);
        face(a, d, c, LevelFacesAsk::Water);
    }
}

// True when all of it is there.
bool goOn()
{
    const std::chrono::steady_clock::time_point begins = std::chrono::steady_clock::now();
    if (!s_work.ground)
    {
        addGround();
        s_work.ground = true;
        return false;
    }
    while (s_work.at < s_work.objects.size())
    {
        if (world::IObject* const object = s_work.objects[s_work.at++].get())
        {
            s_work.materials.clear();
            world::smoke::facesOfObject(object, s_known, s_work.corners, s_work.materials);
            // Panes, wires and leaves hold no light back.
            std::size_t kept = 3 * s_work.kinds.size(), from = kept;
            for (const unsigned int material : s_work.materials)
            {
                const unsigned char kind = kindOf(material);
                if (kind != kThrough)
                {
                    for (int k = 0; k < 3; ++k) s_work.corners[kept++] = s_work.corners[from + k];
                    s_work.kinds.push_back(kind);
                }
                from += 3;
            }
            s_work.corners.resize(kept);
        }
        if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begins).count() > kStep)
            return s_work.at >= s_work.objects.size();
    }
    return true;
}

} // namespace

void answer(LevelFacesAsk& ask)
{
    ask.number = 0;
    if (!(ask.metres > 0.0f) || !world::objectManager || !world::materialManager)
        return;
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const bool same = s_number && std::memcmp(s_done.middle, ask.middle, sizeof(ask.middle)) == 0 && s_done.metres == ask.metres;
    if (s_work.going && (std::memcmp(s_work.middle, ask.middle, sizeof(ask.middle)) != 0 || s_work.metres != ask.metres))
        s_work.going = false;
    if (!s_work.going && same && std::chrono::duration<float>(now - s_looked).count() > kLooks)
    {
        std::vector<world::IObject*> objects;
        s_looked = now;
        if (objectsAbout(ask.middle, ask.metres, objects) != s_done.seen)
            begin(ask);
    }
    else if (!s_work.going && !same)
        begin(ask);
    if (s_work.going && goOn())
    {
        s_work.going = false;
        std::swap(s_work, s_done);
        ++s_number;
        s_looked = now;
    }
    else if (!same)
        return;
    ask.number = s_number;
    std::memcpy(ask.about, s_done.middle, sizeof(s_done.middle));
    ask.about[3] = s_done.metres;
    ask.faces = static_cast<int>(s_done.kinds.size());
    ask.corners = s_done.corners.empty() ? 0 : &s_done.corners[0].x;
    ask.kinds = s_done.kinds.empty() ? 0 : &s_done.kinds[0];
    std::memset(ask.colours, 0, sizeof(ask.colours));
    for (std::size_t i = 0; i < sizeof(kColours) / sizeof(kColours[0]); ++i) std::memcpy(ask.colours[i], kColours[i].colour, sizeof(kColours[i].colour));
    std::memcpy(ask.colours[LevelFacesAsk::Water & 63], kWater, sizeof(kWater));
}

void forget()
{
    s_work = Work();
    s_done.seen = 0;                    // the faces stay: the renderer may be at them still
    s_done.metres = 0.0f;
    s_known.clear();
    s_colours.clear();
}

} // namespace levelfaces
} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
