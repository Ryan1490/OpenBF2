// [CHOSEN, not recovered] See WeaponVariants.h.
#include "WeaponVariants.h"

#include "../Objects/IItemTemplate.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#include "../Objects/IObject.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <list>

namespace dice {
namespace hfe {
namespace kits {

namespace {

const int         kMost = 64;                   // on one level, by wish: nobody may fill the memory of a server with them
const int         kFullAccess = 2;              // of the console: what the files of a mod have

bool                                                              s_read = false;
Rack                                                              s_rack;
std::map<std::string, const world::IObjectTemplate*>              s_made;      // by name; null: tried, and it cannot be made
struct Origin { const world::IObjectTemplate* base; std::vector<std::string> with; float aim[4]; };
std::map<const world::IObjectTemplate*, Origin>                   s_origins;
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
    const std::string whole = variantText(s_rack, weapon, own, accessories, [](const std::string& other) { return world::objectTemplateManager->getTemplate(other) != 0; });
    for (std::string::size_type from = 0, end; (end = whole.find('\n', from)) != std::string::npos; from = end + 1)
        (whole.compare(from, 6, "scale ") == 0 ? scales : text) += whole.substr(from, end + 1 - from);

    const AsTheLevel now(folder);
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
            std::fprintf(stderr, "Accessories: Menu/Accessories/%s, %s\n", name.c_str(), complaint.c_str());
    }
    if (!s_rack.accessories.empty())
        std::fprintf(stderr, "Accessories: %u in %u files\n", static_cast<unsigned int>(s_rack.accessories.size()), static_cast<unsigned int>(names.size()));
    return s_rack;
}

const world::IObjectTemplate* variantOf(const std::string& weapon, const std::vector<std::string>& accessories)
{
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
    const std::string name = variantName(base->getName(), fit);
    const auto known = s_made.find(name);
    if (known != s_made.end())
        return known->second;
    if (!s_loading && s_wished >= kMost)
        return 0;
    s_wished += !s_loading;
    const double since = g_system ? g_system->getWallClockTime() : 0.0;
    const world::IObjectTemplate* const made = make(*base, fit, name);
    s_made[name] = made;
    if (made)
    {
        Origin origin = { base, fit, { 0.0f, 0.0f, 0.0f, 0.0f } };
        for (const std::string& one : fit)
        {
            float eye[4] = {};
            if (std::sscanf(accessoryOf(s_rack, one)->eye.c_str(), "%f/%f/%f/%f", &eye[0], &eye[1], &eye[2], &eye[3]) >= 3)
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

const std::vector<std::string>& accessoriesOn(const world::IObjectTemplate* weapon)
{
    static const std::vector<std::string> none;
    const auto origin = s_origins.find(weapon);
    return origin == s_origins.end() ? none : origin->second.with;
}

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
    for (const std::string& weapon : weapons)
    {
        std::string start = weapon + "__";
        std::transform(start.begin(), start.end(), start.begin(), [](char letter) { return static_cast<char>(std::tolower(static_cast<unsigned char>(letter))); });
        for (const auto& ready : s_rack.ready)
            if (ready.first.compare(0, start.size(), start) == 0)
                use(world::objectTemplateManager->getTemplate(ready.second));
        for (const Accessory* const accessory : fitting(s_rack, weapon))
            if (readyMade(s_rack, weapon, std::vector<std::string>(1, accessory->name)).empty())
                use(variantOf(weapon, std::vector<std::string>(1, accessory->name)));
    }
    s_loading = false;
    std::fprintf(stderr, "Accessories: %d on %u weapons are loaded with the level, %.0f ms\n", count, static_cast<unsigned int>(weapons.size()),
                 g_system ? (g_system->getWallClockTime() - since) * 1000.0 : 0.0);
}

void variantsEnd()
{
    s_wished = 0;
    s_read = false;
    s_rack = Rack();
    s_made.clear();
    s_origins.clear();
}

} // namespace kits
} // namespace hfe
} // namespace dice
