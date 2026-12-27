// [CHOSEN, not recovered] See WeaponVariants.h.
#include "WeaponVariants.h"

#include "../Objects/GeometryPartAccess.h"
#include "../Functions/ModLog.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Objects/IItemTemplate.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/EventManager.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ISoldier.h"
#include "../IEventListener.h"
#if !DEDICATED
#include "../GeneralSettings.h"
#include "../Main/BF2ClientSeams.h"             // g_generalSettings
#include "../Objects/Base/BundleTemplate.h"
#include "../../Sound/SoundObjectTemplate.h"
#endif
#include "../../RendMisc/SightDot.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <set>

namespace dice {
namespace hfe {
namespace kits {

namespace {

const int         kMost = 400;                  // on one level, by wish: nobody may fill the memory of a server with them
const int         kFullAccess = 2;              // of the console: what the files of a mod have
const unsigned    kSoundClass = 9986001;        // SimpleObjectTemplate::addSoundTemplate

bool                                                              s_read = false;
Rack                                                              s_rack;
std::map<std::string, const world::IObjectTemplate*>              s_made;      // by name; null: tried, and it cannot be made
struct Origin { const world::IObjectTemplate* base; std::vector<std::string> with; float aim[4]; std::string mesh; };    // mesh: startOf
std::map<const world::IObjectTemplate*, Origin>                   s_origins;
std::set<std::string>                                             s_meshes;    // made without the iron sights: meshText
#if !DEDICATED
struct Shining { SightDot dot; bool crosshair; };
std::map<const world::IObjectTemplate*, std::vector<Shining> >    s_dots;      // of the weapons he has had in hand, with `glass` in their own space
std::map<const world::IObjectTemplate*, Vec3>                     s_away;      // othersAway
struct Stand { Vec3 own, away; };
std::map<std::pair<const world::IObjectTemplate*, const world::IObjectTemplate*>, Stand> s_stands;   // of the parts: standOn
#endif
bool                                                              s_loading = false;
int                                                               s_wished = 0;

std::string textOfFile(const std::string& path)
{
    std::string text;
    io::IStream* const file = io::fileManager && io::fileManager->fileExists(path)
        ? io::fileManager->open(path, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return text;
    const int size = file->getAvailableBytes();
    if (size > 0 && size < 1024 * 1024)
    {
        text.resize(static_cast<std::size_t>(size));
        text.resize(file->read(&text[0], static_cast<unsigned int>(size)));
    }
    file->release();
    return text;
}

// The file with those of its folder that it includes in their place. One that is included with arguments, or from elsewhere, is left to
// the console.
std::string flattened(const std::string& folder, const std::string& name, int depth)
{
    std::string whole;
    const std::string text = textOfFile(folder + name) + "\n";
    for (std::string::size_type from = 0, end; (end = text.find('\n', from)) != std::string::npos; from = end + 1)
    {
        std::string line = text.substr(from, end - from), first, second, rest;
        for (int word = 0, i = 0; i < static_cast<int>(line.size()); ++i)
        {
            const bool space = std::isspace(static_cast<unsigned char>(line[i])) != 0;
            std::string& into = word == 0 ? first : word == 1 ? second : rest;
            if (!space)
                into += static_cast<char>(word == 0 ? std::tolower(static_cast<unsigned char>(line[i])) : line[i]);
            else if (!into.empty() && word < 2)
                ++word;
        }
        if (first == "include" && rest.empty() && depth < 8 && !second.empty() && second.find_first_of("/\\\"") == std::string::npos)
            whole += flattened(folder, second.find('.') == std::string::npos ? second + ".inc" : second, depth + 1);
        else
            whole += line + "\n";
    }
    return whole;
}

std::string run(const std::string& text)
{
    std::string answer;
    io::mainConsole->executeLine(text, answer, false, false, false, false, true);
    return answer;
}

// The console as the loading of a level has it, and back again.
class AsTheLevel
{
public:
    explicit AsTheLevel(const std::string& folder)
        : m_path(io::mainConsole->getWorkingPath()), m_access(io::mainConsole->getAccess()), m_relative(io::mainConsole->getUseRelativePaths()),
          m_active(world::objectTemplateManager->getActiveObjectTemplate())
    {
        io::mainConsole->setWorkingPath(folder);
        io::mainConsole->setUseRelativePaths(true);
        io::mainConsole->setAccess(kFullAccess);
    }
    ~AsTheLevel()
    {
        io::mainConsole->setWorkingPath(m_path);
        io::mainConsole->setUseRelativePaths(m_relative);
        io::mainConsole->setAccess(m_access);
        world::objectTemplateManager->setActiveObjectTemplate(m_active);
    }

private:
    AsTheLevel(const AsTheLevel&);
    void operator=(const AsTheLevel&);

    const std::string                  m_path;
    const int                          m_access;
    const bool                         m_relative;
    const world::IObjectTemplate* const m_active;
    const world::ObjectTemplateManager::OfItsOwn m_numbers;     // another computer may have none of these, or others
};

const world::IObjectTemplate* make(const world::IObjectTemplate& base, const std::vector<std::string>& accessories, const std::string& name)
{
    const std::string weapon = base.getName(), file = world::objectTemplateManager->getWorkingFolderAndFile(weapon);
    const std::string::size_type slash = file.find_last_of("/\\");
    const std::string folder = slash == std::string::npos ? std::string() : file.substr(0, slash + 1);
    const std::string own = file.empty() ? std::string() : flattened(folder, file.substr(folder.size()), 0);
    if (own.find_first_not_of(" \t\r\n") == std::string::npos)
        return 0;

    // "scale <property> <factor>": the value is in a file that the console reads; the weapon knows it when it is made.
    std::string text, scales;
    const std::string whole = variantText(s_rack, weapon, own, accessories, [](const std::string& other) { return world::objectTemplateManager->getTemplate(other) != 0; },
                                          !DEDICATED);
    for (std::string::size_type from = 0, end; (end = whole.find('\n', from)) != std::string::npos; from = end + 1)
        (whole.compare(from, 6, "scale ") == 0 ? scales : text) += whole.substr(from, end + 1 - from);

    const AsTheLevel now(folder);
#if !DEDICATED
    std::string mesh;
    const std::string lines = meshText(s_rack, weapon, own, accessories, mesh);
    if (!lines.empty() && s_meshes.insert(mesh).second)         // the same for every sight
        run(lines);
    const std::string paint = paintText(s_rack, weapon, accessories, name);
    if (!paint.empty())
        run(paint);
#endif
    run(text);
    world::IObjectTemplate* const made = world::objectTemplateManager->getTemplate(name);
    if (!made || !made->queryInterface(world::IID_IItemTemplate))
        return 0;
    world::objectTemplateManager->setActiveObjectTemplate(made);
    for (std::string::size_type from = 0, end; (end = scales.find('\n', from)) != std::string::npos; from = end + 1)
    {
        const std::string line = scales.substr(from + 6, end - from - 6), property = line.substr(0, line.find(' '));
        const std::string value = run(property + "\n");
        const std::string fresh = scaledWords(value, std::strtod(line.c_str() + property.size(), 0));
        if (!fresh.empty())
            run(property + " " + fresh + "\n");
        if (std::getenv("OPENBF2_MENU_TRACE"))
            std::fprintf(stderr, "Accessories: %s, %s was %s, is %s\n", name.c_str(), property.c_str(), value.c_str(), run(property + "\n").c_str());
    }
    made->preCache();
    return made;
}

} // anonymous namespace

const Rack& rack()
{
    if (s_read || !io::fileManager)
        return s_rack;
    s_read = true;
    std::list<io::FileInfo> files;
    io::fileManager->findFiles("Menu/Accessories", false, files);
    std::vector<std::string> names;
    for (const io::FileInfo& file : files)
    {
        const std::string::size_type slash = file.name.find_last_of("/\\");
        std::string name = slash == std::string::npos ? file.name : file.name.substr(slash + 1);
        std::transform(name.begin(), name.end(), name.begin(), [](char letter) { return static_cast<char>(std::tolower(static_cast<unsigned char>(letter))); });
        if (!file.isDirectory && name.size() > 4 && name.compare(name.size() - 4, 4, ".con") == 0)
            names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    for (const std::string& name : names)
    {
        std::vector<std::string> complaints;
        readAccessories(textOfFile("Menu/Accessories/" + name), s_rack, complaints);
        for (const std::string& complaint : complaints)
            modlog::wrong("Accessories: Menu/Accessories/%s, %s", name.c_str(), complaint.c_str());
    }
    if (!s_rack.accessories.empty())
        std::fprintf(stderr, "Accessories: %u in %u files\n", static_cast<unsigned int>(s_rack.accessories.size()), static_cast<unsigned int>(names.size()));
    return s_rack;
}

const world::IObjectTemplate* variantOf(const std::string& weapon, const std::vector<std::string>& accessories)
{
    std::string first;
    std::vector<std::string> with;
    if (!accessories.empty() && isVariant(rack(), weapon, first, with))
    {
        if (accessories.size() != 1 || accessories[0] != kNothing)
            return variantOf(first, accessories);
        world::IObjectTemplate* const bare = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(first) : 0;
        return bare && bare->queryInterface(world::IID_IItemTemplate) ? bare : 0;
    }
    const world::IObjectTemplate* const base = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(weapon) : 0;
    const std::vector<std::string> fit = base ? chosen(rack(), weapon, accessories) : std::vector<std::string>();
    if (!base || fit.empty())
        return 0;
    const std::string ready = readyMade(s_rack, weapon, fit);
    if (!ready.empty())
    {
        world::IObjectTemplate* const own = world::objectTemplateManager->getTemplate(ready);
        return own && own->queryInterface(world::IID_IItemTemplate) ? own : 0;
    }
    // With a sight that the mod has made, the colours or the lamp go on that weapon.
    std::vector<std::string> left;
    const std::string start = startOf(s_rack, base->getName(), fit, left);
    const world::IObjectTemplate* const from = start == base->getName() ? base : world::objectTemplateManager->getTemplate(start);
    if (!from)
        return 0;
    const std::string name = variantName(from->getName(), left);
    const auto known = s_made.find(name);
    if (known != s_made.end())
        return known->second;
    if (!s_loading && s_wished >= kMost)
        return 0;
    s_wished += !s_loading;
    const double since = g_system ? g_system->getWallClockTime() : 0.0;
    const world::IObjectTemplate* const made = make(*from, left, name);
    s_made[name] = made;
    if (made)
    {
        Origin origin = { base, fit, { 0.0f, 0.0f, 0.0f, 0.0f }, from->getName() };
        for (const std::string& one : left)
        {
            float eye[4] = {};
            if (std::sscanf(aimedWith(s_rack, weapon, *accessoryOf(s_rack, one)).c_str(), "%f/%f/%f/%f", &eye[0], &eye[1], &eye[2], &eye[3]) >= 3)
                for (int i = 0; i < 4; ++i)
                    origin.aim[i] += (std::max)(i < 3 ? -0.5f : -20.0f, (std::min)(i < 3 ? 0.5f : 20.0f, eye[i]));
        }
        s_origins[made] = origin;
    }
    std::fprintf(stderr, "Accessories: %s %s, %.1f ms\n", name.c_str(), made ? "made" : "cannot be made", g_system ? (g_system->getWallClockTime() - since) * 1000.0 : 0.0);
    return made;
}

const world::IObjectTemplate* baseOf(const world::IObjectTemplate* weapon)
{
    if (s_origins.empty())
        return weapon;
    const auto origin = s_origins.find(weapon);
    return origin == s_origins.end() ? weapon : origin->second.base;
}

What whatIs(const world::IObjectTemplate* weapon)
{
    What what = { weapon->getName(), std::vector<std::string>(), weapon->getName() };
    const auto origin = s_origins.find(weapon);
    if (origin != s_origins.end())
    {
        what.weapon = origin->second.base->getName();
        what.with = origin->second.with;
        what.mesh = origin->second.mesh;
    }
    else
        isVariant(rack(), weapon->getName(), what.weapon, what.with);
    return what;
}

const std::vector<std::string>& accessoriesOn(const world::IObjectTemplate* weapon)
{
    static const std::vector<std::string> none;
    const auto origin = s_origins.find(weapon);
    return origin == s_origins.end() ? none : origin->second.with;
}

#if !DEDICATED
namespace {

// Of that name, and with a file: the component that plays them makes empty ones for every weapon.
SoundObjectTemplate* soundNamed(const std::string& name)
{
    SoundObjectTemplate* const sound = static_cast<SoundObjectTemplate*>(world::objectTemplateManager->getTemplate(name, kSoundClass));
    ISoundTemplate* const own = sound ? sound->impl() : 0;
    return own && own->getFilename() && *own->getFilename() ? sound : 0;
}

bool ends(const std::string& name, const std::string& end)
{
    return name.size() > end.size() && std::equal(end.rbegin(), end.rend(), name.rbegin(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
}

} // anonymous namespace

SoundObjectTemplate* soundOf(const world::IObjectTemplate* weapon, const std::string& which)
{
    const auto origin = s_origins.empty() ? s_origins.end() : s_origins.find(weapon);
    if (origin == s_origins.end() || !world::objectTemplateManager)
        return 0;
    const world::BundleTemplate* const made = static_cast<const world::BundleTemplate*>(const_cast<world::IObjectTemplate*>(weapon)->queryImplementation(world::CID_BundleTemplate));
    for (int i = 0, count = made ? made->getNoTemplates() : 0; i < count; ++i)
    {
        const std::string name = made->getTemplate(i);
        if ((name[0] == 'S' || name[0] == 's') && name[1] == '_' && ends(name, "_" + which))
            if (SoundObjectTemplate* const sound = soundNamed(name))
                return sound;
    }
    return soundNamed("S_" + origin->second.mesh + "_" + which);        // the mod leaves it to the component to hang them on
}
#endif

bool aimOf(const world::IObjectTemplate* weapon, float (&shift)[4])
{
    const auto origin = s_origins.empty() ? s_origins.end() : s_origins.find(weapon);
    if (origin == s_origins.end())
        return false;
    std::copy(origin->second.aim, origin->second.aim + 4, shift);
    return shift[0] != 0.0f || shift[1] != 0.0f || shift[2] != 0.0f || shift[3] != 0.0f;
}

void preCache(const world::IObjectTemplate* thing)
{
    if (!thing || !const_cast<world::IObjectTemplate*>(thing)->queryInterface(world::IID_IItemTemplate))
        return;
    thing->preCache();                                      // of a weapon: its projectile
    if (world::IObject* const one = thing->createObject())
    {
        one->init();
        one->forceDestroy();
    }
}

void preCacheVariants(const std::vector<std::string>& weapons)
{
    if (rack().accessories.empty() || !world::objectTemplateManager)
        return;
    const double since = g_system ? g_system->getWallClockTime() : 0.0;
    int count = 0;
    const auto use = [&count](const world::IObjectTemplate* weapon) {
        preCache(weapon);
        count += weapon != 0;
    };
    s_loading = true;
    std::set<std::string> known;
    for (const std::string& listed : weapons)
    {
        std::string weapon = listed;
        std::vector<std::string> with;
        if (isVariant(s_rack, listed, weapon, with))
            use(world::objectTemplateManager->getTemplate(weapon));         // no kit has it
        if (!known.insert(weapon).second)
            continue;
        std::string start = weapon + "__";
        std::transform(start.begin(), start.end(), start.begin(), [](char letter) { return static_cast<char>(std::tolower(static_cast<unsigned char>(letter))); });
        for (const auto& ready : s_rack.ready)
            if (ready.first.compare(0, start.size(), start) == 0)
                use(world::objectTemplateManager->getTemplate(ready.second));
        for (const Accessory* const accessory : fitting(s_rack, weapon))
            if (isHeavy(s_rack, weapon, *accessory) && readyMade(s_rack, weapon, std::vector<std::string>(1, accessory->name)).empty())
                use(variantOf(weapon, std::vector<std::string>(1, accessory->name)));
    }
    s_loading = false;
    std::fprintf(stderr, "Accessories: %d on %u weapons are loaded with the level, %.0f ms\n", count, static_cast<unsigned int>(weapons.size()),
                 g_system ? (g_system->getWallClockTime() - since) * 1000.0 : 0.0);
}

#if !DEDICATED
namespace {

// Of a weapon, in its own space.
std::vector<Shining> dotsFor(const world::IObjectTemplate* weapon)
{
    std::vector<Shining> all;
    double up = 0.0;
    const What what = whatIs(weapon);
    for (const Dot& told : dotsWith(rack(), what.weapon, what.with, up, what.mesh))
    {
        if (!io::fileManager->fileExists(told.texture))
        {
            modlog::wrong("Accessories: %s is not there, so it is not seen in the sight of %s", told.texture.c_str(), weapon->getName().c_str());
            continue;
        }
        Shining one = {};
        one.crosshair = told.crosshair;
        SightDot& dot = one.dot;
        std::snprintf(dot.texture, sizeof dot.texture, "%s", told.texture.c_str());
        dot.across = static_cast<float>(told.across * 0.017453292519943);
        dot.red = static_cast<float>(told.colour[0]);
        dot.green = static_cast<float>(told.colour[1]);
        dot.blue = static_cast<float>(told.colour[2]);
        dot.wide = static_cast<float>(told.wide);
        dot.high = static_cast<float>(told.high);
        dot.round = told.round;
        dot.glass = Mat4::getIdentity();
        dot.glass.m[5] = dot.glass.m[10] = static_cast<float>(std::cos(up * 0.017453292519943));
        dot.glass.m[6] = static_cast<float>(std::sin(up * 0.017453292519943));
        dot.glass.m[9] = -dot.glass.m[6];
        for (int axis = 0; axis < 3; ++axis)
            dot.glass.m[12 + axis] = static_cast<float>(told.glass[axis]);
        all.push_back(one);
    }
    View view;
    if (viewWith(rack(), what.weapon, what.with, view, what.mesh) && view.night)
    {
        if (all.empty())
            modlog::wrong("Accessories: %s has a view for the night, but no dot that says where its glass is", weapon->getName().c_str());
        else
        {
            SightDot& first = all[0].dot;
            first.gain = static_cast<float>(view.gain);
            first.nightRed = static_cast<float>(view.colour[0]);
            first.nightGreen = static_cast<float>(view.colour[1]);
            first.nightBlue = static_cast<float>(view.colour[2]);
        }
    }
    return all;
}

class DotTeller final : public IEventListener
{
public:
    bool listens = false;

    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id != kSightDotEvent || !data)
            return;
        world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
        world::IObject* const body = player && player->hasFirstPersonView() ? player->getVehicle() : 0;
        world::ISoldier* const soldier = body ? static_cast<world::ISoldier*>(body->queryInterface(world::IID_ISoldier)) : 0;
        world::IObject* const weapon = soldier ? soldier->getActiveWeapon(0) : 0;
        if (!weapon)
            return;
        auto known = s_dots.find(weapon->getTemplate());
        if (known == s_dots.end())
            known = s_dots.insert(std::make_pair(weapon->getTemplate(), dotsFor(weapon->getTemplate()))).first;
        SightDot& answer = *static_cast<SightDot*>(data);
        const int number = answer.number;
        if (number < 0 || number >= static_cast<int>(known->second.size()))
            return;
        const Shining& one = known->second[number];
        answer = one.dot;
        answer.number = number;
        answer.glass.fullMult(one.dot.glass, weapon->getAbsoluteTransformation());
        if (one.crosshair && g_generalSettings)
        {
            const GeneralSettingsRgba chosen = static_cast<IGeneralSettings*>(g_generalSettings)->getCrosshairColor();
            answer.red = static_cast<float>(chosen.red) / 255.0f;
            answer.green = static_cast<float>(chosen.green) / 255.0f;
            answer.blue = static_cast<float>(chosen.blue) / 255.0f;
        }
    }
};

DotTeller s_dotTeller;

} // anonymous namespace
#endif

#if !DEDICATED
namespace {

// The mesh for the others is the same one, or a simpler one of the same size: their middles tell how far it lies from his own. False: they are
// not loaded yet.
bool apart(void* geometry, Vec3& away)
{
    away = Vec3::getZero();
    if (world::geometry_part::getSubgeomCount(geometry) < 2)
        return true;
    const int before = world::geometry_part::getSubgeom(geometry), level = world::geometry_part::getLod(geometry);
    Vec3 middles[2];
    bool known = true;
    for (int i = 0; i < 2; ++i)
    {
        world::geometry_part::setSubgeom(geometry, i);
        world::geometry_part::setLod(geometry, 0);
        const float* const box = world::geometry_part::getLocalBounds(geometry);
        middles[i].x = 0.5f * (box[0] + box[3]);
        middles[i].y = 0.5f * (box[1] + box[4]);
        middles[i].z = 0.5f * (box[2] + box[5]);
        known = known && box[3] > box[0];
    }
    world::geometry_part::setSubgeom(geometry, before);
    world::geometry_part::setLod(geometry, level);
    away.x = middles[1].x - middles[0].x;
    away.y = middles[1].y - middles[0].y;
    away.z = middles[1].z - middles[0].z;
    return known;
}

} // anonymous namespace

bool othersAway(const world::IObject& weapon, Vec3& away)
{
    const auto found = s_away.find(weapon.getTemplate());
    if (found != s_away.end())
    {
        away = found->second;
        return true;
    }
    away = Vec3::getZero();
    void* const geometry = world::object_detail::LayoutAccess::geometry(const_cast<world::IObject*>(&weapon));
    if (!geometry || !apart(geometry, away))
        return false;
    s_away[weapon.getTemplate()] = away;
    return true;
}
#endif

void standOn(const world::IObject& weapon, world::IObject& part, void* weaponGeometry, void* partGeometry, bool others)
{
#if !DEDICATED
    Mat4 place = part.getRelativeTransformation();
    const std::pair<const world::IObjectTemplate*, const world::IObjectTemplate*> key(weapon.getTemplate(), part.getTemplate());
    auto known = s_stands.find(key);
    if (known == s_stands.end())
    {
        Vec3 whole, piece;
        if (!apart(weaponGeometry, whole) || !apart(partGeometry, piece))
            return;
        const Stand stand = { { place.m[12], place.m[13], place.m[14] }, { whole.x - piece.x, whole.y - piece.y, whole.z - piece.z } };
        known = s_stands.insert(std::make_pair(key, stand)).first;
        if (std::getenv("OPENBF2_MENU_TRACE"))
            std::fprintf(stderr, "Accessories: %s on %s, for the others %.1f %.1f %.1f mm away\n", part.getTemplate()->getName().c_str(), weapon.getTemplate()->getName().c_str(),
                         1000.0f * stand.away.x, 1000.0f * stand.away.y, 1000.0f * stand.away.z);
    }
    const Stand& stand = known->second;
    const float x = stand.own.x + (others ? stand.away.x : 0.0f), y = stand.own.y + (others ? stand.away.y : 0.0f), z = stand.own.z + (others ? stand.away.z : 0.0f);
    if (place.m[12] == x && place.m[13] == y && place.m[14] == z)
        return;
    place.m[12] = x;
    place.m[13] = y;
    place.m[14] = z;
    part.setRelativeTransformation(place);
#endif
}

void dotsBegin()
{
#if !DEDICATED
    bool any = !rack().dots.empty();
    for (const Accessory& one : s_rack.accessories)
        any = any || !one.dots.empty();
    if (any && !s_dotTeller.listens && eventManager)
        s_dotTeller.listens = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_dotTeller, 0);
#endif
}

void variantsEnd()
{
#if !DEDICATED
    s_dots.clear();
    s_stands.clear();
    s_away.clear();
#endif
    s_wished = 0;
    s_read = false;
    s_rack = Rack();
    s_made.clear();
    s_origins.clear();
    s_meshes.clear();
}

} // namespace kits
} // namespace hfe
} // namespace dice
