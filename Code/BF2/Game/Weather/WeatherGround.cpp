// [CHOSEN, not recovered] docs/weather.md
#include "WeatherGround.h"

#if !DEDICATED

#include "WeatherEngine.h"
#include "WeatherPattern.h"
#include "WeatherSound.h"

#include "../../Physics/Material.h"
#include "../../Physics/MaterialManager.h"
#include "../../Physics/MMCell.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace dice {
namespace hfe {

namespace world { extern IBase* materialManager; }

namespace weather {

namespace {

enum Ground : unsigned char { Other, Soft, Hard };      // earth, grass, sand; rock, streets, roofs

struct Materials
{
    std::vector<unsigned char> ground;  // enum Ground, by the number of the material
    std::vector<bool> metal;
    int  snow, mud, tallMud, puddle;    // -1: this mod has none
    int  tallGrass;
};
Materials s_materials;
bool s_known = false;
std::thread::id s_thread;               // the one that asks; any other gets the map's own

// By the names, which mods keep: those of Battlefield 2, and the words that others make theirs of.
Ground groundOf(const std::string& name)
{
    static const char* const never[] = { "armor", "armour", "human", "body", "bullet", "shell", "deton", "explo", "blast", "missile", "grenade",
                                         "rocket", "mine", "webmat", "ademat", "gebmat", "knife", "tank", "vehicle", "glass", "water", "heli",
                                         "plane", "torpedo", "penetrat", "flame", "soldier", "ship", "mm", "obj", "snow", "ice", "ladder", "barbed" };
    static const char* const soft[] = { "grass", "dirt", "sand", "gravel", "mud", "leaves_on", "earth", "soil", "field", "ground", "forest" };
    static const char* const hard[] = { "tarmac", "asphalt", "road", "rock", "stone", "concrete", "cement", "brick", "cobble", "pavement", "tiles",
                                        "stairs", "wood", "metal_solid", "metal_plate", "roof", "sandbag" };
    const auto has = [&](const char* const* words, size_t count) {
        return std::any_of(words, words + count, [&](const char* word) { return name.find(word) != std::string::npos; });
    };
    if (name.find("sandbag") == 0 && name.find('+') == std::string::npos)
        return Hard;
    if (has(never, sizeof(never) / sizeof(never[0])))
        return Other;
    return has(soft, sizeof(soft) / sizeof(soft[0])) ? Soft : has(hard, sizeof(hard) / sizeof(hard[0])) ? Hard : Other;
}

world::MaterialManager* manager() { return static_cast<world::MaterialManager*>(world::materialManager); }

void learn()
{
    s_known = true;
    s_materials = Materials();
    std::map<std::string, int> numbers;
    for (const auto& one : manager()->getMaterialMap())
        if (one.second && one.first < 65536u)
        {
            const std::string name = lower(one.second->getName());
            numbers.insert(std::make_pair(name, static_cast<int>(one.first)));
            if (s_materials.ground.size() <= one.first)
            {
                s_materials.ground.resize(one.first + 1, Other);
                s_materials.metal.resize(one.first + 1, false);
            }
            s_materials.ground[one.first] = groundOf(name);
            s_materials.metal[one.first] = name.find("metal") != std::string::npos || name.find("armor") != std::string::npos;
        }
    const auto named = [&](const char* role, const char* first, const char* second) {
        if (const std::vector<std::string>* const names = file().material(role))
            for (const std::string& name : *names)
            {
                const std::map<std::string, int>::const_iterator found = numbers.find(lower(name));
                if (found != numbers.end())
                    return found->second;
            }
        for (const char* name : { first, second })
        {
            const std::map<std::string, int>::const_iterator found = numbers.find(name);
            if (found != numbers.end())
                return found->second;
        }
        return -1;
    };
    s_materials.snow = named("snow", "snow", "pr_snow_ground");
    s_materials.mud = named("mud", "mud_wet", "mud");
    s_materials.puddle = named("puddle", "water_puddle", "puddle");
    s_materials.tallMud = named("", "mud_grass_tall", "");
    s_materials.tallGrass = named("", "grass_tall", "");
    const char* const roles[] = { "soft", "hard", "never" };
    const Ground grounds[] = { Soft, Hard, Other };
    for (int i = 0; i < 3; ++i)
        if (const std::vector<std::string>* const names = file().material(roles[i]))
            for (const std::string& name : *names)
            {
                const std::map<std::string, int>::const_iterator found = numbers.find(lower(name));
                if (found != numbers.end())
                    s_materials.ground[found->second] = grounds[i];
            }
}

// --- the sky over a place ---

struct Spot
{
    int    x, y, z;
    double until;                       // of the weather's clock; 0: empty
    bool   open;
};
const float  kSpot = 1.5f;              // metres
const double kStays = 30.0;             // seconds: a house may come down
Spot s_spots[2048];

bool gives(Sense sense, unsigned int other, int material, int index)
{
    if (material < 0)
        return false;
    world::IMMCell* const cell = manager()->getCell(other, static_cast<unsigned int>(material));
    return cell && (sense == Heard ? cell->getSoundTemplate(index, true) != 0
                    : sense == Seen ? cell->getEffectTemplate(index, true) != 0 : cell->getDecalTemplate(index, true) != 0);
}

} // namespace

void groundBegins()
{
    s_known = false;
    s_thread = std::this_thread::get_id();
    for (Spot& spot : s_spots)
        spot.until = 0.0;
}

bool groundChanges() { return current().active() && (current().wet() > 0.0f || current().cover() > 0.0f); }

bool lineIsOpen(const Vec3& from, const Vec3& way, float& at, bool& metal)
{
    at = 0.0f;
    metal = false;
    if (!world::objectManager)
        return true;
    world::ObjectFlagPredicatorEx predicator(0x1000100u, 8u);           // as the reverberation of BfSound asks
    world::IObject* object = 0;
    Vec3 point = { 0.0f, 0.0f, 0.0f }, normal = { 0.0f, 0.0f, 0.0f };
    int material = -1;
    if (!world::objectManager->intersectLine(object, point, normal, material, from, way, &predicator, false, true, false, true, 0))
        return true;
    const float x = point.x - from.x, y = point.y - from.y, z = point.z - from.z;
    at = std::sqrt(x * x + y * y + z * z);
    if (!s_known && world::materialManager)
        learn();
    metal = material >= 0 && static_cast<size_t>(material) < s_materials.metal.size() && s_materials.metal[material];
    return false;
}

bool openAbove(const Vec3& place)
{
    const double now = current().now();
    const int x = static_cast<int>(std::floor(place.x / kSpot)), y = static_cast<int>(std::floor(place.y / (2.0f * kSpot))),
              z = static_cast<int>(std::floor(place.z / kSpot));
    Spot& spot = s_spots[(static_cast<unsigned>(x) * 73856093u ^ static_cast<unsigned>(y) * 19349663u ^ static_cast<unsigned>(z) * 83492791u) % 2048u];
    if (!(spot.until > now && spot.until <= now + kStays && spot.x == x && spot.y == y && spot.z == z))
    {
        spot.x = x;
        spot.y = y;
        spot.z = z;
        const Vec3 from = { place.x, place.y + 0.5f, place.z }, up = { 0.0f, 60.0f, 0.0f };
        float height = 0.0f;
        bool metal = false;
        spot.open = lineIsOpen(from, up, height, metal);
        spot.until = now + kStays;
    }
    return spot.open;
}

namespace {

enum Lies { LiesNothing, LiesSnow, LiesWater, LiesMud };

// What is on a ground under the open sky, without looking up. `ground`: what it is itself.
Lies liesAt(int material, const Vec3& place, float up, Ground& ground)
{
    ground = Other;
    if (material < 0 || up < 0.5f || !groundChanges() || !world::materialManager || std::this_thread::get_id() != s_thread)
        return LiesNothing;
    if (!s_known)
        learn();
    if (static_cast<size_t>(material) < s_materials.ground.size())
        ground = static_cast<Ground>(s_materials.ground[material]);
    if (ground == Other)
        return LiesNothing;
    const Weather& weather = current();
    const State& state = weather.state();
    const float half = halfOfMap();
    const float fallen = half > 0.0f ? weather.fallenAt(place.x / half, place.z / half) : 1.0f;
    const float cover = state.coverBefore + (state.cover - state.coverBefore) * fallen;
    const float wet = state.wetBefore + (state.wet - state.wetBefore) * fallen;
    if (cover > 0.02f && pattern::snowOn(cover, pattern::at(pattern::Patches, place.x, place.z)) > 0.5f)
        return LiesSnow;
    if (wet > 0.35f && up > 0.97f
        && pattern::at(pattern::Puddles, place.x, place.z) < pattern::puddleShare(wet, land().hollowAt(place.x, place.z)))
        return LiesWater;
    return wet > 0.5f && ground == Soft ? LiesMud : LiesNothing;
}

} // namespace

bool snowLies() { return current().active() && current().cover() > 0.02f && std::this_thread::get_id() == s_thread; }

bool snowAt(int material, const Vec3& place, float up)
{
    Ground ground;
    return liesAt(material, place, up, ground) == LiesSnow && openAbove(place);
}

int groundAs(Sense sense, unsigned int other, int material, int index, const Vec3& place, float up)
{
    Ground ground;
    const Lies lies = liesAt(material, place, up, ground);
    if (lies == LiesNothing)
        return material;
    const int shown = lies == LiesSnow ? s_materials.snow : lies == LiesWater ? s_materials.puddle
                      : material == s_materials.tallGrass && s_materials.tallMud >= 0 ? s_materials.tallMud : s_materials.mud;
    const bool given = shown == material || gives(sense, other, shown, index);
    const bool ownSteps = !given && lies == LiesSnow && sense == Heard && other == kFootSteps && sounds::hasStepInSnow(index);
    if ((!given && !ownSteps) || !openAbove(place))
        return material;
    return given ? shown : kOwnSnow;
}

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
