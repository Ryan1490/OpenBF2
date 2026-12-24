// [CHOSEN, not recovered] See MapPlan.h. The square around the combat area is that of the infomap tool that many mods
// ship (python/infomap, by worldlife).

#include "MapPlan.h"

#include "MapDescription.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>

namespace dice {
namespace hfe {
namespace mapinfo {

namespace {

const char kBlank[] = " \t\r\n\v\f";

std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    for (std::size_t at = line.find_first_not_of(kBlank); at != std::string::npos; at = line.find_first_not_of(kBlank, at))
    {
        const bool quoted = line[at] == '"';                    // a text of several words; up to the end where the mark is not closed
        const std::size_t from = quoted ? at + 1 : at;
        const std::size_t end = (std::min)(line.size(), quoted ? line.find('"', from) : line.find_first_of(kBlank, from));
        words.push_back(line.substr(from, end - from));
        at = quoted && end < line.size() ? end + 1 : end;
        while (quoted && end == line.size() && !words.back().empty() && std::strchr(kBlank, words.back().back()))
            words.back().pop_back();
    }
    return words;
}

// Calls `use` with the words of each line that is not a remark, the first one in lower case.
template <class Use> void eachLine(const std::string& text, Use use)
{
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        std::vector<std::string> words = wordsOf(line);
        if (words.size() < 2)
            continue;
        words[0] = lower(words[0]);
        if (words[0] != "rem")
            use(words);
    }
}

std::vector<double> numbersOf(const std::string& text)      // "78.808/154.114/-53.510"
{
    std::vector<double> numbers;
    std::istringstream stream(text);
    for (std::string one; std::getline(stream, one, '/');)
        numbers.push_back(std::atof(one.c_str()));
    return numbers;
}

struct Spawner
{
    std::string vehicle[3];
    double      soonest, latest;
};

struct PlacedSpawner
{
    Spawner of;
    int     flag;                           // -1: none
    double  x, z;
};

std::vector<std::pair<std::string, std::string> > s_vehicles;       // a part of the name, and the kind

double sizeOfArea(const std::vector<Place>& corners)
{
    double twice = 0.0;
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        const Place& a = corners[i];
        const Place& b = corners[(i + 1) % corners.size()];
        twice += a.x * b.z - b.x * a.z;
    }
    return std::fabs(twice) / 2.0;
}

} // anonymous namespace

void callThem(const std::vector<std::string>& vehicles)
{
    s_vehicles.clear();
    for (const std::string& one : vehicles)
    {
        const std::string::size_type is = one.find('=');
        if (is != std::string::npos && is != 0)
            s_vehicles.push_back(std::make_pair(lower(one.substr(0, is)), one.substr(is + 1)));
    }
}

std::string kindOf(const std::string& vehicle)
{
    const std::string name = lower(vehicle);
    for (const auto& part : s_vehicles)
        if (name.find(part.first) != std::string::npos)
            return part.second;
    return std::string();
}

void eachWords(const std::string& text, const std::function<void(const std::string& what, const std::vector<std::string>& with)>& line)
{
    eachLine(text, [&line](const std::vector<std::string>& words) { line(words[0], std::vector<std::string>(words.begin() + 1, words.end())); });
}

std::string withRuns(const std::string& path, const std::function<std::string(const std::string&)>& read, int deep)
{
    std::string all;
    std::istringstream lines(read(path));
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string what, file;
        words >> what >> file;
        std::string folder = path.substr(0, path.rfind('/') == std::string::npos ? 0 : path.rfind('/'));
        bool inside = lower(what) == "run" && !file.empty() && deep > 0;
        while (inside && file.compare(0, 3, "../") == 0)
        {
            inside = !folder.empty();
            folder.erase(folder.rfind('/') == std::string::npos ? 0 : folder.rfind('/'));
            file.erase(0, 3);
        }
        const std::string text = inside ? withRuns(folder.empty() ? file : folder + "/" + file, read, deep - 1) : std::string();
        all += text.empty() ? line + "\n" : text;
    }
    return all;
}

std::string outsideRuns(const std::string& scripts, const std::function<std::string(const std::string&)>& read)
{
    std::string all;
    eachLine(scripts, [&](const std::vector<std::string>& words) {
        std::string file = words[1];
        std::size_t at = 0;
        while (file.compare(at, 3, "../") == 0)
            at += 3;
        if (words[0] == "run" && at > 0 && lower(file.substr(at)).compare(0, 8, "objects/") == 0)
            all += read(file.substr(at)) + "\n";
    });
    return all;
}

// The ifs of the console, in as far as such scripts have them: two words that are the same, or not.
std::string runWith(const std::string& script, const std::vector<std::string>& arguments)
{
    struct Fork { bool outside, taken, now; };
    std::vector<Fork> forks;
    int remarks = 0;
    std::string out;
    std::istringstream lines(script);
    for (std::string line; std::getline(lines, line);)
    {
        std::vector<std::string> words = wordsOf(line);
        const std::string what = words.empty() ? std::string() : lower(words[0]);
        if (what == "beginrem" || what == "endrem")
            remarks = (std::max)(0, remarks + (what == "beginrem" ? 1 : -1));
        if (what.empty() || remarks || what == "endrem" || what == "rem")
            continue;
        for (std::string& word : words)
            if (word.size() == 6 && lower(word).compare(0, 5, "v_arg") == 0 && word[5] >= '1' && word[5] <= '8')
                word = static_cast<std::size_t>(word[5] - '1') < arguments.size() ? arguments[word[5] - '1'] : std::string();
        const bool differs = words.size() > 3 && (words[2] == "!=" || lower(words[2]) == "notequals");
        const bool holds = words.size() > 3 ? (words[1] == words[3]) != differs : words.size() == 2 && std::atoi(words[1].c_str()) != 0;
        const bool runs = forks.empty() || forks.back().now;
        if (what == "if")
            forks.push_back(Fork{ runs, runs && holds, runs && holds });
        else if (what == "elseif" || what == "else")
        {
            if (forks.empty())
                continue;
            Fork& fork = forks.back();
            fork.now = fork.outside && !fork.taken && (what == "else" || holds);
            fork.taken = fork.taken || fork.now;
        }
        else if (what == "endif")
        {
            if (!forks.empty())
                forks.pop_back();
        }
        else if (runs)
        {
            out += what;
            for (std::size_t i = 1; i < words.size(); ++i)
                out += " \"" + words[i] + "\"";
            out += '\n';
        }
    }
    return out;
}

void armiesOf(Plan& plan, const std::string& scripts, const std::function<std::string(const std::string&)>& read)
{
    eachLine(scripts, [&](const std::vector<std::string>& words) {
        if (words[0] != "run" || words.size() < 3 || words[1].compare(0, 3, "../") != 0)
            return;
        const std::string::size_type begin = words[1].find_first_not_of("./");
        if (begin == std::string::npos)
            return;
        const Plan told = planOf("", "", runWith(read(words[1].substr(begin)), std::vector<std::string>(words.begin() + 2, words.end())));
        for (int team = 1; team <= 2; ++team)
            if (plan.team[team].empty())
                plan.team[team] = told.team[team];
    });
}

std::string kindOfType(int vehicleHudType)
{
    static const char* const kTypes[] = { "tank", "apc", "helicopter", "jeep", "jet", "antiair", "boat" };
    return vehicleHudType >= 0 && vehicleHudType < 7 ? kTypes[vehicleHudType] : "";
}

std::string kindOf(const std::string& vehicle, const std::string& byType)
{
    const std::string byName = kindOf(vehicle);
    return byType.empty() || (byType == "helicopter" && byName == "attackHelicopter") ? byName : byType;
}

Look lookOf(const std::string& tweak)
{
    Look look;
    std::string told, type;
    eachLine(tweak, [&](const std::vector<std::string>& words) {
        if (words[0] == "objecttemplate.vehiclehud.hudname" && look.name.empty())
            look.name = words[1];
        else if (words[0] == "objecttemplate.vehiclehud.minimapicon" && look.icon.empty())
            look.icon = words[1];
        else if (words[0] == "objecttemplate.vehiclehud.vehicletype" && look.kind.empty())
        {
            look.kind = kindOfType(std::atoi(words[1].c_str()));
        }
        else if (words[0] == "objecttemplate.createcomponent" && lower(words[1]) == "strategicobject" && look.asset.empty())
            look.asset = "asset";
        else if (words[0] == "objecttemplate.strategicobject.intacticon" && look.assetIcon.empty())
            look.assetIcon = words[1];
        else if (words[0] == "objecttemplate.radio.destroyedmessage")
            told = told.empty() ? lower(words[1]) : told;
        else if (words[0] == "objecttemplate.setvehicletype" && type.empty())
            type = lower(words[1]);             // the parts of a vehicle have none
    });
    static const char* const kAssets[][2] = { { "artillery", "artillery" }, { "satellite", "radar" }, { "uav", "uav" } };
    for (const auto& one : kAssets)
        if (!look.asset.empty() && told.compare(0, std::strlen(one[0]), one[0]) == 0)
            look.asset = one[1];
    static const char* const kGuns[][2] = { { "vtstationarymg", "mg" }, { "vtaagun", "aaGun" }, { "vtatgun", "atGun" }, { "vtartillery", "mortar" } };
    for (const auto& one : kGuns)
        if (look.asset.empty() && type == one[0])
            look.gun = one[1];
    return look;
}

// ServerGameLogic::getDefaultNumberOfTickets: the first size that is not smaller than the level's, else the largest.
int ticketsOf(const std::string& scripts, const std::string& mode, int size, int team)
{
    std::map<int, int> bySize;
    int always = -1;
    eachLine(scripts, [&](const std::vector<std::string>& words) {
        if (words[0] == "gamelogic.setdefaultnumberofticketsex" && words.size() > 3 && std::atoi(words[2].c_str()) == team)
            bySize[std::atoi(words[1].c_str())] = std::atoi(words[3].c_str());
        else if (words[0] == "gamelogic.setdefaultnumberoftickets" && words.size() > 2 && std::atoi(words[1].c_str()) == team)
            always = std::atoi(words[2].c_str());
    });
    if (bySize.empty())
        return always;
    const std::map<int, int>::const_iterator found = bySize.lower_bound(lower(mode) == "gpm_coop" ? 16 : size);
    return found != bySize.end() ? found->second : bySize.rbegin()->second;
}

Plan planOf(const std::string& objects, const std::string& terrain, const std::string& init)
{
    Plan plan;
    eachLine(terrain, [&plan](const std::vector<std::string>& words) {
        if (words[0] == "heightmapcluster.setheightmapsize")
            plan.size = std::atof(words[1].c_str());
    });
    eachLine(init, [&plan](const std::vector<std::string>& words) {
        const int team = std::atoi(words[1].c_str());
        if (words[0] == "gamelogic.setteamname" && words.size() > 2 && (team == 1 || team == 2))
            plan.team[team] = words[2];
    });

    std::map<std::string, Flag> flags;      // templates, by name in lower case
    std::map<std::string, Spawner> spawners;
    std::vector<PlacedSpawner> placed;
    bool ofSpawner = false;                 // the object that is being placed
    Flag* flag = 0;
    Spawner* spawner = 0;                   // the template that is being described
    std::string object, placedFlag;         // the object that is being placed, and the last one of them that is a flag
    std::vector<std::vector<Place> > areas;
    std::vector<int> areaFor;               // CombatArea.vehicles: 0 land, 1 sea, 2 air, 3 helicopters, 4 all, 5 both of the air
    eachLine(objects, [&](const std::vector<std::string>& words) {
        const std::string& what = words[0];
        if (what == "weapontemplate.maxrange")
            plan.ranges = true;
        if (what == "objecttemplate.create" && words.size() > 2)
        {
            flag = 0;
            spawner = 0;
            if (lower(words[1]) == "controlpoint")
            {
                Flag one;
                one.name = words[2];
                flag = &(flags[lower(words[2])] = one);
            }
            else if (lower(words[1]) == "objectspawner")
            {
                Spawner one;
                one.soonest = one.latest = -1.0;
                spawner = &(spawners[lower(words[2])] = one);
            }
        }
        else if (flag && what == "objecttemplate.team")
            flag->team = std::atoi(words[1].c_str());
        else if (flag && what == "objecttemplate.controlpointid")
            flag->id = std::atoi(words[1].c_str());
        else if (flag && what == "objecttemplate.setcontrolpointname")
            flag->name = words[1];
        else if (flag && what == "objecttemplate.unabletochangeteam")
            flag->base = std::atoi(words[1].c_str()) != 0;
        else if (flag && what == "objecttemplate.radius")
            flag->radius = std::atof(words[1].c_str());
        else if (flag && what == "objecttemplate.timetogetcontrol")
            flag->toGet = std::atof(words[1].c_str());
        else if (flag && what == "objecttemplate.timetolosecontrol")
            flag->toLose = std::atof(words[1].c_str());
        else if (flag && (what == "objecttemplate.areavalueteam1" || what == "objecttemplate.areavalueteam2"))
            flag->value[what[what.size() - 1] - '1'] = std::atoi(words[1].c_str());
        else if (flag && what == "objecttemplate.minnrtotakecontrol")
            flag->least = (std::max)(1, std::atoi(words[1].c_str()));
        else if (flag && what == "objecttemplate.enemyticketlosswhencaptured")
            flag->loss = std::atoi(words[1].c_str());
        else if (flag && what == "objecttemplate.onlytakeablebyteam")
            flag->only = std::atoi(words[1].c_str());
        else if (flag && what == "objecttemplate.radiusvehicle")
            flag->radiusVehicle = std::atof(words[1].c_str());
        else if (flag && (what == "objecttemplate.radiusoffset" || what == "objecttemplate.capturebox"))
        {
            const std::vector<double> at = numbersOf(words[1]);
            if (at.size() == 3)
            {
                double* const to[2] = { what[15] == 'r' ? &flag->centreX : &flag->box[0], what[15] == 'r' ? &flag->centreZ : &flag->box[1] };
                *to[0] = at[0];
                *to[1] = at[2];
            }
        }
        else if (spawner && what == "objecttemplate.minspawndelay")
            spawner->soonest = std::atof(words[1].c_str());
        else if (spawner && what == "objecttemplate.maxspawndelay")
            spawner->latest = std::atof(words[1].c_str());
        else if (spawner && what == "objecttemplate.setobjecttemplate" && words.size() > 2)
        {
            const int team = std::atoi(words[1].c_str());
            if (team >= 0 && team <= 2)
                spawner->vehicle[team] = words[2];
        }
        else if (what == "object.create")
        {
            object = lower(words[1]);
            const std::map<std::string, Spawner>::iterator one = spawners.find(object);
            ofSpawner = one != spawners.end();
            if (ofSpawner)
            {
                const PlacedSpawner here = { one->second, -1, 0.0, 0.0 };
                placed.push_back(here);
            }
        }
        else if (what == "object.absoluteposition")
        {
            const std::vector<double> at = numbersOf(words[1]);
            if (at.size() == 3 && ofSpawner)
            {
                placed.back().x = at[0];
                placed.back().z = at[2];
            }
            const std::map<std::string, Flag>::iterator one = flags.find(object);
            if (one == flags.end() || at.size() != 3)
                return;
            Flag here = one->second;
            here.x = at[0];
            here.z = at[2];
            plan.flags.push_back(here);
            placedFlag = object;
        }
        else if (what == "object.rotation" && !plan.flags.empty() && placedFlag == object)
            plan.flags.back().turn = std::atof(words[1].c_str());       // up to the first bar
        else if (what == "object.setcontrolpointid")
        {
            if (ofSpawner)
                placed.back().flag = std::atoi(words[1].c_str());
        }
        else if (what == "combatarea.create")
        {
            areas.push_back(std::vector<Place>());
            areaFor.push_back(4);
        }
        else if (what == "combatarea.vehicles" && !areas.empty())
            areaFor.back() = std::atoi(words[1].c_str());
        else if (what == "combatarea.addareapoint" && !areas.empty())
        {
            const std::vector<double> at = numbersOf(words[1]);
            if (at.size() == 2)
            {
                const Place corner = { at[0], at[1] };
                areas.back().push_back(corner);
            }
        }
    });

    for (std::size_t p = 0; p < placed.size(); ++p)
    {
        int at = -1;
        for (std::size_t i = 0; i < plan.flags.size(); ++i)
            if (plan.flags[i].id >= 0 && plan.flags[i].id == placed[p].flag)
                at = static_cast<int>(i);
        const int owner = at >= 0 && (plan.flags[at].team == 1 || plan.flags[at].team == 2) ? plan.flags[at].team : 0;
        // ControlPoint::setTeam gives its spawners the side that took it. ObjectSpawner::spawnObject makes the vehicle that its
        // template names for that side, and nothing when it names none.
        for (int step = 0; step < 3; ++step)
        {
            const int team = step == 0 ? owner : step == owner ? 0 : step;       // the owner, then who else can have it
            const bool later = step != 0;
            if (later && (team == 0 || at < 0 || plan.flags[at].base || (plan.flags[at].only && plan.flags[at].only != team)))
                continue;
            const Placed one = { placed[p].of.vehicle[team], team, placed[p].x, placed[p].z, placed[p].of.soonest,
                                 (std::max)(placed[p].of.soonest, placed[p].of.latest), at, later, static_cast<int>(p) };
            if (!one.vehicle.empty())
                plan.placed.push_back(one);
        }
    }

    // The editor has written the corners of some levels twice (Great Wall).
    for (std::size_t i = 0; i < areas.size(); ++i)
    {
        const std::size_t half = areas[i].size() / 2;
        bool twice = half > 2 && areas[i].size() % 2 == 0;
        for (std::size_t k = 0; twice && k < half; ++k)
            twice = areas[i][k].x == areas[i][k + half].x && areas[i][k].z == areas[i][k + half].z;
        if (twice)
            areas[i].resize(half);
    }
    for (int sky = 0; sky < 2 && plan.area.empty(); ++sky)      // that of planes only when there is no other
        for (std::size_t i = 0; i < areas.size(); ++i)
            if (areas[i].size() > 2 && (sky != 0 || areaFor[i] == 4 || areaFor[i] < 2) && sizeOfArea(areas[i]) > sizeOfArea(plan.area))
                plan.area = areas[i];

    // All of it, and every flag: the main base of a side often lies outside of the area of the soldiers.
    std::vector<Place> around = plan.area;
    for (std::size_t i = 0; i < plan.flags.size(); ++i)
    {
        const Place at = { plan.flags[i].x, plan.flags[i].z };
        const double most = plan.size > 0.0 ? plan.size / 2.0 : 1.0e6;
        if (at.x >= -most && at.x <= most && at.z >= -most && at.z <= most)
            around.push_back(at);
    }
    if (around.empty())
    {
        plan.side = plan.size;
        return plan;
    }
    Place low = around[0], high = around[0];
    for (std::size_t i = 0; i < around.size(); ++i)
    {
        low.x = (std::min)(low.x, around[i].x);
        low.z = (std::min)(low.z, around[i].z);
        high.x = (std::max)(high.x, around[i].x);
        high.z = (std::max)(high.z, around[i].z);
    }
    plan.middle.x = (low.x + high.x) / 2.0;
    plan.middle.z = (low.z + high.z) / 2.0;
    plan.side = (std::max)(100.0, 1.15 * (std::max)(high.x - low.x, high.z - low.z));
    if (plan.size > 0.0)
    {
        plan.side = (std::min)(plan.side, plan.size);
        const double most = (plan.size - plan.side) / 2.0;      // the square stays inside the terrain
        plan.middle.x = (std::min)(most, (std::max)(-most, plan.middle.x));
        plan.middle.z = (std::min)(most, (std::max)(-most, plan.middle.z));
    }
    return plan;
}

} // namespace mapinfo
} // namespace hfe
} // namespace dice
