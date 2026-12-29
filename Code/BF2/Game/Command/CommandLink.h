#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: what the server tells a client about the command of his team, and what
// he may ask for. Text, one fact a line, the first line "v 1"; a line nobody knows is skipped, so either side may be
// newer than the other. Nothing here needs the engine: Code/Tests/bot_commander.cpp.
//
// A client only writes to a server that has spoken first, and neither does anything to one that does not know the block.

#include "DropList.h"
#include "Route.h"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace command {

const unsigned int kStateBlock = 0x434D4453u;       // "CMDS", server to client
const unsigned int kOrderBlock = 0x434D444Fu;       // "CMDO", client to server
const std::size_t kOrderBytes = 2048;               // of one block of orders; more is thrown away

// ---- names, as they are written

enum Post { PostGuns, PostSatellite, PostUav, kPosts };
enum Asset { AssetScan, AssetDrone, AssetArtillery, AssetCrate, AssetVehicle, kAssets };
enum Job { JobNone, JobMove, JobTake, JobHold, JobDestroy, JobRepair, JobTransport, JobFollow, JobCover, JobBoard, kJobs };      // the last two are only told, not asked for
enum Progress { ProgressGoing, ProgressEngaged, ProgressDone, ProgressAbandoned, ProgressRefused, kProgresses };
enum Stance { StanceFree, StanceFollow, StanceHold, StanceRegroup, StanceMount, kStances };

inline const char* postName(int post)
{
    static const char* const names[kPosts] = {"guns", "satellite", "uav"};
    return post >= 0 && post < kPosts ? names[post] : "none";
}
inline const char* assetName(int asset)
{
    static const char* const names[kAssets] = {"scan", "drone", "artillery", "crate", "vehicle"};
    return asset >= 0 && asset < kAssets ? names[asset] : "none";
}
inline const char* jobName(int job)
{
    static const char* const names[kJobs] = {"none", "move", "take", "hold", "destroy", "repair", "transport", "follow", "cover", "board"};
    return job >= 0 && job < kJobs ? names[job] : "none";
}
inline const char* progressName(int progress)
{
    static const char* const names[kProgresses] = {"going", "engaged", "done", "abandoned", "refused"};
    return progress >= 0 && progress < kProgresses ? names[progress] : "going";
}
inline const char* stanceName(int stance)
{
    static const char* const names[kStances] = {"free", "follow", "hold", "regroup", "mount"};
    return stance >= 0 && stance < kStances ? names[stance] : "free";
}
// The number of a name in one of the lists above, -1 for a stranger.
inline int numberOf(const char* (*nameOf)(int), int count, const std::string& name)
{
    for (int i = 0; i < count; ++i)
        if (name == nameOf(i))
            return i;
    return -1;
}

// A name of the level or of a player as one word.
inline std::string word(const std::string& text)
{
    std::string one = text;
    for (std::size_t i = 0; i < one.size(); ++i)
        if (static_cast<unsigned char>(one[i]) <= ' ')
            one[i] = '_';
    return one.empty() ? "-" : one;
}

// ---- the state, server to client

// health in per cent; cut: those that stand at a flag which the side has lost (PostFlags.h), and that do not serve it; flag: that one, -1: none; back: the flag
// is his again, and in so many seconds they serve
struct PostState { int post = PostGuns; int health = 100; int standing = 0; int total = 0; int cut = 0; int flag = -1; int back = 0; };
// Seconds left and in all; `damage`: how many of those because what it needs is damaged (0 as long as nothing says so).
struct TimerState { int asset = AssetScan; int left = 0; int whole = 0; int damage = 0; };
// Of the assets that a mod has written (docs/command-assets.md): its place in what the server has told, how many there are left (-1: no end), why not now.
struct OwnState { int asset = 0; int left = 0, whole = 0, charges = -1; std::string why; };
// Of the vehicles that can fall (DropList.h), by their place there: seconds until the next one of it, how many there still are in this round (-1: no end), how many stand on the
// map, why not now. And what a squad would like to have when it asks for one.
struct DropState { int place = 0; int left = 0, whole = 0, remain = -1, there = 0; std::string why; };
struct WishState { int squad = 0; std::string vehicle; };
struct SetState { int squad = 0; std::string what; std::vector<int> notches; };         // how that squad would like to have it: assetName(), or the name that the mod gives it
// What a squad wants of a commander who is a player, and for which the game itself has no request: by the name of the asset, and where (docs/squads.md).
struct WantState { int squad = 0; std::string what; bool placed = false; int x = 0, z = 0; };
struct SquadState
{
    int squad = 0;
    int job = JobNone, progress = ProgressGoing;
    std::string target;
    int metres = 0, seconds = 0;
    std::string why;
};
// own: he has been told so himself, and not with his squad
struct BotState { int player = -1; int stance = StanceFree; int role = -1; int job = JobNone, progress = ProgressGoing; std::string target; int metres = 0; std::string why; bool own = false; };
struct AdviceState { int number = 0, squad = 0; int job = JobNone; std::string target, why; int left = 0; };
// What a leader has told one of his players alone (a bot has it in BotState): to that player and to his leader. The place is that of the order; of JobFollow it is nowhere.
struct PersonalState { int player = -1; int job = JobNone; int x = 0, z = 0; };
struct RepairState { int post = PostGuns; int player = -1, metres = 0, seconds = 0; };
struct DownState { int player = -1, seconds = 0; };         // who lies there, and for how long he can be helped up
struct Refusal { std::string what, why; };
// How near the commander is to what stands of his (enum Reach of Reach.h), for himself alone. post 0: there is no limit; seconds: until he loses what he
// still has; x, z: the installation that is nearest to him, if one stands.
struct ReachState { int level = 2; int post = 0, link = 0, seconds = 0; bool stands = false; int x = 0, z = 0; };

// docs/command-assets.md: what is jammed for this player now. camera: the picture that he looks at, from above or through the eyes of somebody.
struct JamState { bool map = false, lock = false, camera = false; };
// A jammed place, for who commands, and for the whole side that jams. other: it is the enemy's, and as wide as he is known to be about; left: seconds, -1: not known.
// mode: how what looks does so, "sweep", "cone", "pulse" or "steady"; heading: of a cone, degrees from north.
struct ZoneState { int id = 0; bool other = false; int x = 0, z = 0, radius = 0, left = -1; std::string effect; int squad = 0; std::string mode; int heading = 0;
    std::string look;                       // how its circle is drawn, when the mod says so: lookOf() of AssetBook.h
    std::string end; std::vector<route::Place> way;         // the way that it flies along, and what it does at the end of it (Route.h)
    bool flies = false; int goesX = 0, goesZ = 0;           // its own: it goes along a way or with a squad now, tenths of a metre a second to the east and to the north
};

// The beam of a zone that looks: since which tick of the server it goes round, and how many milliseconds a turn takes. The marks of those whom it finds come where it is.
struct BeamState { int id = 0; int tick = 0; int period = 0; };

// The drone of the game on the small map of the game, which knows circles alone: where it looks now, and how wide. A cone is the smallest circle around it. False: it is
// where the game has it.
const float kConeHalf = 35.0f;              // degrees to either side: Flights.cpp
const float kPulseWave = 0.45f;             // of the time from one pulse to the next: so long its wave takes to the edge
const int kDroneZone = 900000 + AssetDrone; // its number among the zones: beyond those that are counted, and small enough for link::whole
const int kScanZone = 900000 + AssetScan;   // likewise the line of a scan, "scan" (ScanLine.h): its beam says since when it goes and how long it takes
inline bool droneCircle(const std::vector<ZoneState>& zones, float& x, float& z, float& metres)
{
    for (std::size_t i = 0; i < zones.size(); ++i)
    {
        const ZoneState& one = zones[i];
        if (one.other || one.effect != "look" || one.id != kDroneZone || one.radius <= 0)
            continue;
        const float turn = 3.14159265f / 180.0f;
        const bool cone = one.mode == "cone";
        metres = static_cast<float>(one.radius);
        if (cone)
            metres /= 2.0f * std::cos(kConeHalf * turn);
        x = one.x + (cone ? metres * std::sin(one.heading * turn) : 0.0f);
        z = one.z + (cone ? metres * std::cos(one.heading * turn) : 0.0f);
        return true;
    }
    return false;
}

// Where men of his side come out of the sky now (docs/command-assets.md), for those who may: the number of that place to come in, the squad it is for (0: everybody), how
// many can still come and for how many seconds.
struct LandingState { int group = 0, squad = 0, x = 0, z = 0, radius = 0, places = 0, left = 0; };
// What flies about a place for his side and shoots (likewise). asset: its place in the book; x, z, high, wide: metres; angle: where it is on its circle when this is said, in
// thousandths of a turn, clockwise from north (Orbit.h); speed: metres a second; guns: he is the one who aims; aims: where it shoots now, for the commander.
struct ShipState { int id = 0, asset = 0, x = 0, z = 0, high = 0, wide = 0, angle = 0, speed = 0, left = 0; bool guns = false, aims = false; int aimX = 0, aimZ = 0; };

struct State
{
    bool speaks = false;                    // false: the server does not know any of this
    bool botCommands = false;               // a bot holds the post of commander
    int assist = 2;                         // what the AI does beside a player at the post: 0 nothing .. 3 decides; -1: there is none
    ReachState reach;
    bool cameras = true;                    // whether the cameras of the mates can be looked through now (docs/cameras.md)
    bool looks = true;                      // to a commander: whether this match has them for him at all
    bool measured = false;                  // what the drone of his side sees comes as measurements of the server (docs/ability-radar.md): the map marks nobody by itself
    JamState jam;
    std::vector<ZoneState> zones;
    std::vector<PersonalState> personal;
    std::vector<BeamState> beams;           // also of the drone of the game over one place, which is no zone
    std::vector<LandingState> landings;
    std::vector<ShipState> ships;
    std::vector<PostState> posts;
    std::vector<TimerState> timers;
    std::vector<OwnState> owns;
    std::vector<DropState> drops;
    std::vector<WishState> wishes;
    std::vector<SetState> sets;             // to the commander alone
    std::vector<WantState> wants;
    std::vector<SquadState> squads;
    std::vector<BotState> bots;
    std::vector<AdviceState> advice;
    std::vector<RepairState> repairs;
    std::vector<DownState> downs;
    std::vector<Refusal> refusals;          // of what this client asked for since the last one
};

// docs/cameras.md: how torn what comes over the satellite dish of a side is, 0 to 1, for the picture of a camera and for its sound alike. Where there is no dish, or the server
// does not say how it is, both are whole.
const float kWorn = 0.45f;
// How well an installation of his side serves it, in per cent: 0 when none of them stands, 100 where the level has none or the server does not say.
inline int serves(const State& state, int post)
{
    for (std::size_t i = 0; i < state.posts.size(); ++i)
        if (state.posts[i].post == post && state.posts[i].total > 0)
            return state.posts[i].standing > 0 ? state.posts[i].health : 0;
    return 100;
}
inline float torn(int health) { return health < 25 ? 1.0f : health < 60 ? kWorn : 0.0f; }
inline float torn(const State& state) { return state.jam.camera ? 1.0f : torn(serves(state, PostSatellite)); }

inline std::string write(const State& state)
{
    std::ostringstream out;
    out << "v 1\n";
    out << "commander " << (state.botCommands ? "bot" : "-") << ' ' << state.assist << '\n';
    if (!state.cameras || !state.looks)
        out << "cameras " << (state.looks ? "0" : "off") << '\n';
    if (state.measured)
        out << "measured 1\n";
    if (state.jam.map || state.jam.lock || state.jam.camera)
        out << "jam " << (state.jam.map ? 1 : 0) << ' ' << (state.jam.lock ? 1 : 0) << ' ' << (state.jam.camera ? 1 : 0) << '\n';
    for (std::size_t i = 0; i < state.zones.size(); ++i)
    {
        const ZoneState& one = state.zones[i];
        out << "zone " << one.id << ' ' << (one.other ? "other" : "own") << ' ' << one.x << ' ' << one.z << ' ' << one.radius << ' ' << one.left << ' ' << word(one.effect) << ' '
            << one.squad;
        if (!one.mode.empty() || !one.way.empty())
            out << ' ' << word(one.mode) << ' ' << one.heading;
        if (!one.way.empty())
            out << ' ' << word(one.end) << ' ' << route::write(one.way);
        if (!one.look.empty())
            out << " l=" << word(one.look);          // the last one, so that a client that does not know it reads the others as before
        out << '\n';
        if (one.flies)
            out << "goes " << one.id << ' ' << one.goesX << ' ' << one.goesZ << '\n';
    }
    for (std::size_t i = 0; i < state.beams.size(); ++i)
        out << "beam " << state.beams[i].id << ' ' << state.beams[i].tick << ' ' << state.beams[i].period << '\n';
    for (std::size_t i = 0; i < state.landings.size(); ++i)
    {
        const LandingState& one = state.landings[i];
        out << "land " << one.group << ' ' << one.squad << ' ' << one.x << ' ' << one.z << ' ' << one.radius << ' ' << one.places << ' ' << one.left << '\n';
    }
    for (std::size_t i = 0; i < state.ships.size(); ++i)
    {
        const ShipState& one = state.ships[i];
        out << "ship " << one.id << ' ' << one.asset << ' ' << one.x << '/' << one.z << ' ' << one.high << ' ' << one.wide << ' ' << one.angle << ' ' << one.speed << ' ' << one.left << ' '
            << (one.guns ? 1 : 0) << ' ' << (one.aims ? 1 : 0) << ' ' << one.aimX << '/' << one.aimZ << '\n';
    }
    if (state.reach.post > 0)
        out << "reach " << state.reach.level << ' ' << state.reach.post << ' ' << state.reach.link << ' ' << state.reach.seconds << ' ' << (state.reach.stands ? 1 : 0) << ' '
            << state.reach.x << ' ' << state.reach.z << '\n';
    for (std::size_t i = 0; i < state.posts.size(); ++i)
        out << "asset " << postName(state.posts[i].post) << ' ' << state.posts[i].health << ' ' << state.posts[i].standing << ' '
            << state.posts[i].total << ' ' << state.posts[i].cut << ' ' << state.posts[i].flag << ' ' << state.posts[i].back << '\n';
    for (std::size_t i = 0; i < state.timers.size(); ++i)
        out << "timer " << assetName(state.timers[i].asset) << ' ' << state.timers[i].left << ' ' << state.timers[i].whole << ' '
            << state.timers[i].damage << '\n';
    for (std::size_t i = 0; i < state.owns.size(); ++i)
        out << "own " << state.owns[i].asset << ' ' << state.owns[i].left << ' ' << state.owns[i].whole << ' ' << state.owns[i].charges << ' ' << word(state.owns[i].why) << '\n';
    for (std::size_t i = 0; i < state.drops.size(); ++i)
        out << "drop " << state.drops[i].place << ' ' << state.drops[i].left << ' ' << state.drops[i].whole << ' ' << state.drops[i].remain << ' ' << state.drops[i].there << ' '
            << word(state.drops[i].why) << '\n';
    for (std::size_t i = 0; i < state.wishes.size(); ++i)
        out << "wish " << state.wishes[i].squad << ' ' << word(state.wishes[i].vehicle) << '\n';
    for (std::size_t i = 0; i < state.sets.size(); ++i)
    {
        out << "set " << state.sets[i].squad << ' ' << word(state.sets[i].what);
        for (std::size_t k = 0; k < state.sets[i].notches.size(); ++k)
            out << (k ? "," : " ") << state.sets[i].notches[k];
        out << '\n';
    }
    for (std::size_t i = 0; i < state.wants.size(); ++i)
    {
        out << "want " << state.wants[i].squad << ' ' << word(state.wants[i].what);
        if (state.wants[i].placed)
            out << ' ' << state.wants[i].x << ' ' << state.wants[i].z;
        out << '\n';
    }
    for (std::size_t i = 0; i < state.squads.size(); ++i)
    {
        const SquadState& one = state.squads[i];
        out << "squad " << one.squad << ' ' << jobName(one.job) << ' ' << progressName(one.progress) << ' ' << word(one.target) << ' '
            << one.metres << ' ' << one.seconds << ' ' << word(one.why) << '\n';
    }
    for (std::size_t i = 0; i < state.bots.size(); ++i)
    {
        const BotState& one = state.bots[i];
        out << "bot " << one.player << ' ' << stanceName(one.stance) << ' ' << one.role << ' ' << jobName(one.job) << ' '
            << progressName(one.progress) << ' ' << word(one.target) << ' ' << one.metres << ' ' << word(one.why) << ' ' << (one.own ? 1 : 0) << '\n';
    }
    for (std::size_t i = 0; i < state.personal.size(); ++i)
        out << "personal " << state.personal[i].player << ' ' << jobName(state.personal[i].job) << ' ' << state.personal[i].x << ' ' << state.personal[i].z << '\n';
    for (std::size_t i = 0; i < state.advice.size(); ++i)
    {
        const AdviceState& one = state.advice[i];
        out << "advice " << one.number << ' ' << one.squad << ' ' << jobName(one.job) << ' ' << word(one.target) << ' ' << word(one.why)
            << ' ' << one.left << '\n';
    }
    for (std::size_t i = 0; i < state.repairs.size(); ++i)
        out << "repair " << postName(state.repairs[i].post) << ' ' << state.repairs[i].player << ' ' << state.repairs[i].metres << ' '
            << state.repairs[i].seconds << '\n';
    for (std::size_t i = 0; i < state.downs.size(); ++i)
        out << "down " << state.downs[i].player << ' ' << state.downs[i].seconds << '\n';
    for (std::size_t i = 0; i < state.refusals.size(); ++i)
        out << "refused " << word(state.refusals[i].what) << ' ' << word(state.refusals[i].why) << '\n';
    return out.str();
}

namespace link {

const std::size_t kAssetName = 40;         // letters of what a mod adds: that of its template, JammerControlObject. AssetBook.cpp takes no longer ones
inline bool isName(const std::string& text)
{
    if (text.empty() || text.size() > kAssetName)
        return false;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (!((text[i] >= 'a' && text[i] <= 'z') || (text[i] >= '0' && text[i] <= '9') || text[i] == '_' || text[i] == '-' || text[i] == '.'))
            return false;
    return true;
}

inline std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    std::istringstream in(line);
    std::string one;
    while (words.size() < 16 && in >> one)
        words.push_back(one);
    return words;
}
inline bool whole(const std::string& text, int& value)
{
    char* end = 0;
    const long read = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end || read < -1000000 || read > 1000000)
        return false;
    value = static_cast<int>(read);
    return true;
}
// "-120/340"
inline bool pair(const std::string& text, int& x, int& z)
{
    const std::string::size_type stroke = text.find('/');
    return stroke != std::string::npos && whole(text.substr(0, stroke), x) && whole(text.substr(stroke + 1), z);
}
// Without a break: more than one number is all or nothing.
inline bool wholes(const std::vector<std::string>& words, std::size_t from, int* const* values, std::size_t count)
{
    if (words.size() < from + count)
        return false;
    for (std::size_t i = 0; i < count; ++i)
        if (!whole(words[from + i], *values[i]))
            return false;
    return true;
}

// What a server names is a file of the mod. The manager of the files takes a name with a drive in it as it is, and that way also one on another computer (docs/command-assets.md, "What a
// client takes"). A picture in Menu/Pages of the mod: nothing but what such a name is made of, and no way out of there. The lines of a mod are read by the same rule.
inline bool isPlain(const std::string& name)
{
    if (name.empty() || name.size() > 80 || name[0] == '/' || name[0] == '.' || name.find("..") != std::string::npos)
        return false;
    for (const char one : name)
        if (!((one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || (one >= '0' && one <= '9') || one == '_' || one == '-' || one == '.' || one == '/'))
            return false;
    return true;
}
// The same, or "game:" and any picture of the archives of the mod.
inline bool isPicture(const std::string& name)
{
    const std::string::size_type from = name.compare(0, 5, "game:") == 0 ? 5 : 0;
    if (name.size() <= from || name.size() > 125 || name.find("..") != std::string::npos || name.find_first_of(":\"", from) != std::string::npos)
        return false;
    for (const char one : name)
        if (static_cast<unsigned char>(one) < 32)
            return false;
    return true;
}
// "snow,#b28cff,1,12", as lookOf() of AssetBook.h writes it. A word that this client does not know is one, too.
inline bool isLook(const std::string& text)
{
    std::vector<std::string> parts(1);
    for (const char one : text)
        if (one == ',')
            parts.push_back(std::string());
        else
            parts.back() += one;
    return parts.size() == 4 && isPlain(parts[0]) && (parts[1] == "-" || (parts[1].size() == 7 && parts[1][0] == '#' && parts[1].find_first_not_of("0123456789abcdef", 1) == std::string::npos))
        && !parts[2].empty() && !parts[3].empty() && (parts[2] + parts[3]).find_first_not_of("0123456789.") == std::string::npos;
}

inline bool notches(const std::string& text, std::vector<int>& all)
{
    all.clear();
    std::istringstream in(text);
    std::string one;
    while (std::getline(in, one, ','))
    {
        int notch = 0;
        if (all.size() >= 6 || !whole(one, notch) || notch < -1 || notch > 999)
            return false;
        all.push_back(notch);
    }
    return !all.empty();
}

} // namespace link

// Text that is not a state leaves `state` as it was and answers false; a line that makes no sense is skipped.
inline bool read(const std::string& text, State& state)
{
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.compare(0, 2, "v ") != 0)
        return false;
    State next;
    next.speaks = true;
    while (std::getline(in, line))
    {
        const std::vector<std::string> words = link::wordsOf(line);
        if (words.empty())
            continue;
        const std::string& what = words[0];
        if (what == "commander" && words.size() >= 3)
        {
            next.botCommands = words[1] == "bot";
            link::whole(words[2], next.assist);
        }
        else if (what == "cameras" && words.size() >= 2)
        {
            next.looks = words[1] != "off";
            next.cameras = next.looks && words[1] != "0";
        }
        else if (what == "measured" && words.size() >= 2)
            next.measured = words[1] != "0";
        else if (what == "jam" && words.size() >= 4)
        {
            next.jam.map = words[1] == "1";
            next.jam.lock = words[2] == "1";
            next.jam.camera = words[3] == "1";
        }
        else if (what == "zone" && words.size() >= 9)
        {
            ZoneState one;
            int* const values[] = {&one.x, &one.z, &one.radius, &one.left};
            std::size_t told = words.size();
            if (told > 9 && words[told - 1].compare(0, 2, "l=") == 0)
            {
                const std::string look = words[--told].substr(2);
                if (link::isLook(look))
                    one.look = look;
            }
            one.other = words[2] == "other";
            one.effect = words[7] == "-" ? std::string() : words[7];
            if (link::whole(words[1], one.id) && link::wholes(words, 3, values, 4) && link::whole(words[8], one.squad) && one.radius > 0 && next.zones.size() < 8)
            {
                if (told >= 11 && link::whole(words[10], one.heading))
                    one.mode = words[9] == "-" ? std::string() : words[9];
                if (told >= 13 && route::read(words[12], one.way))
                    one.end = words[11];
                next.zones.push_back(one);
            }
        }
        else if (what == "goes" && words.size() >= 4)
        {
            int id = 0, goes[2] = {0, 0};
            int* const values[] = {&goes[0], &goes[1]};
            if (link::whole(words[1], id) && link::wholes(words, 2, values, 2) && std::abs(goes[0]) < 3000 && std::abs(goes[1]) < 3000)
                for (std::size_t i = 0; i < next.zones.size(); ++i)
                    if (next.zones[i].id == id && !next.zones[i].other)
                    {
                        next.zones[i].flies = true;
                        next.zones[i].goesX = goes[0];
                        next.zones[i].goesZ = goes[1];
                    }
        }
        else if (what == "beam" && words.size() >= 4)
        {
            BeamState one;
            char* end = 0;
            const long tick = std::strtol(words[2].c_str(), &end, 10);         // a server that runs for days has more of them than whole() takes
            if (*end == 0 && end != words[2].c_str() && link::whole(words[1], one.id) && link::whole(words[3], one.period) && one.period > 0 && next.beams.size() < 8)
            {
                one.tick = static_cast<int>(tick);
                next.beams.push_back(one);
            }
        }
        else if (what == "land" && words.size() >= 8)
        {
            LandingState one;
            int* const values[] = {&one.group, &one.squad, &one.x, &one.z, &one.radius, &one.places, &one.left};
            if (link::wholes(words, 1, values, 7) && one.group > 0 && one.squad >= 0 && one.places > 0 && next.landings.size() < 8)
                next.landings.push_back(one);
        }
        else if (what == "ship" && words.size() >= 12)
        {
            ShipState one;
            int guns = 0, aims = 0;
            int* const values[] = {&one.high, &one.wide, &one.angle, &one.speed, &one.left, &guns, &aims};
            if (link::whole(words[1], one.id) && link::whole(words[2], one.asset) && link::pair(words[3], one.x, one.z) && link::wholes(words, 4, values, 7)
                && link::pair(words[11], one.aimX, one.aimZ) && one.wide > 0 && one.asset >= 0 && next.ships.size() < 8)
            {
                one.guns = guns != 0;
                one.aims = aims != 0;
                next.ships.push_back(one);
            }
        }
        else if (what == "reach" && words.size() >= 8)
        {
            ReachState one;
            int there = 0;
            int* const values[] = {&one.level, &one.post, &one.link, &one.seconds, &there, &one.x, &one.z};
            if (link::wholes(words, 1, values, 7) && one.level >= 0 && one.level <= 2 && one.post > 0)
            {
                one.stands = there != 0;
                next.reach = one;
            }
        }
        else if (what == "asset" && words.size() >= 5)
        {
            PostState one;
            one.post = numberOf(postName, kPosts, words[1]);
            int* const values[] = {&one.health, &one.standing, &one.total};
            if (one.post >= 0 && link::wholes(words, 2, values, 3))
            {
                if (words.size() >= 6)          // a server that is older does not say it
                    link::whole(words[5], one.cut);
                if (words.size() >= 7)
                    link::whole(words[6], one.flag);
                if (words.size() >= 8)
                    link::whole(words[7], one.back);
                next.posts.push_back(one);
            }
        }
        else if (what == "timer" && words.size() >= 5)
        {
            TimerState one;
            one.asset = numberOf(assetName, kAssets, words[1]);
            int* const values[] = {&one.left, &one.whole, &one.damage};
            if (one.asset >= 0 && link::wholes(words, 2, values, 3))
                next.timers.push_back(one);
        }
        else if (what == "own" && words.size() >= 6)
        {
            OwnState one;
            int* const values[] = {&one.asset, &one.left, &one.whole, &one.charges};
            one.why = words[5] == "-" ? std::string() : words[5];
            if (link::wholes(words, 1, values, 4) && one.asset >= 0)
                next.owns.push_back(one);
        }
        else if (what == "drop" && words.size() >= 7)
        {
            DropState one;
            int* const values[] = {&one.place, &one.left, &one.whole, &one.remain, &one.there};
            one.why = words[6] == "-" ? std::string() : words[6];
            if (link::wholes(words, 1, values, 5) && one.place >= 0 && one.place < static_cast<int>(drops::kMost) && next.drops.size() < drops::kMost)
                next.drops.push_back(one);
        }
        else if (what == "wish" && words.size() >= 3)
        {
            WishState one;
            one.vehicle = words[2];
            if (link::whole(words[1], one.squad) && one.squad > 0 && one.squad < 10 && drops::isVehicle(one.vehicle) && next.wishes.size() < 9)
                next.wishes.push_back(one);
        }
        else if (what == "set" && words.size() >= 4)
        {
            SetState one;
            one.what = words[2];
            if (link::whole(words[1], one.squad) && one.squad > 0 && one.squad < 10 && link::isName(one.what) && link::notches(words[3], one.notches) && next.sets.size() < 64)
                next.sets.push_back(one);
        }
        else if (what == "want" && (words.size() == 3 || words.size() >= 5))
        {
            WantState one;
            one.what = words[2];
            int* const values[] = {&one.x, &one.z};
            one.placed = words.size() >= 5;
            if (link::whole(words[1], one.squad) && one.squad > 0 && one.squad < 10 && link::isName(one.what) && (!one.placed || link::wholes(words, 3, values, 2)) && next.wants.size() < 40)
                next.wants.push_back(one);
        }
        else if (what == "squad" && words.size() >= 8)
        {
            SquadState one;
            one.job = numberOf(jobName, kJobs, words[2]);
            one.progress = numberOf(progressName, kProgresses, words[3]);
            one.target = words[4];
            one.why = words[7];
            int* const values[] = {&one.metres, &one.seconds};
            if (link::whole(words[1], one.squad) && one.job >= 0 && one.progress >= 0 && link::wholes(words, 5, values, 2))
                next.squads.push_back(one);
        }
        else if (what == "personal" && words.size() >= 5)
        {
            PersonalState one;
            int* const values[] = {&one.x, &one.z};
            one.job = numberOf(jobName, kJobs, words[2]);
            if (link::whole(words[1], one.player) && link::wholes(words, 3, values, 2) && one.job > JobNone && next.personal.size() < 8)
                next.personal.push_back(one);
        }
        else if (what == "bot" && words.size() >= 6)
        {
            BotState one;
            one.stance = numberOf(stanceName, kStances, words[2]);
            one.job = numberOf(jobName, kJobs, words[4]);
            one.progress = numberOf(progressName, kProgresses, words[5]);
            if (words.size() >= 10 && link::whole(words[7], one.metres))        // a server that is older does not say where
            {
                one.target = words[6] == "-" ? std::string() : words[6];
                one.why = words[8] == "-" ? std::string() : words[8];
                one.own = words[9] == "1";
            }
            if (link::whole(words[1], one.player) && link::whole(words[3], one.role) && one.stance >= 0 && one.job >= 0 && one.progress >= 0)
                next.bots.push_back(one);
        }
        else if (what == "advice" && words.size() >= 7)
        {
            AdviceState one;
            one.job = numberOf(jobName, kJobs, words[3]);
            one.target = words[4];
            one.why = words[5];
            int* const values[] = {&one.number, &one.squad};
            if (one.job >= 0 && link::wholes(words, 1, values, 2) && link::whole(words[6], one.left))
                next.advice.push_back(one);
        }
        else if (what == "repair" && words.size() >= 5)
        {
            RepairState one;
            one.post = numberOf(postName, kPosts, words[1]);
            int* const values[] = {&one.player, &one.metres, &one.seconds};
            if (one.post >= 0 && link::wholes(words, 2, values, 3))
                next.repairs.push_back(one);
        }
        else if (what == "down" && words.size() >= 3)
        {
            DownState one;
            int* const values[] = {&one.player, &one.seconds};
            if (link::wholes(words, 1, values, 2))
                next.downs.push_back(one);
        }
        else if (what == "refused" && words.size() >= 3)
        {
            Refusal one;
            one.what = words[1];
            one.why = words[2];
            next.refusals.push_back(one);
        }
    }
    state = next;
    return true;
}

// ---- an order, client to server

enum OrderKind { OrderNothing, OrderToSquad, OrderToBot, OrderStance, OrderRole, OrderAdvice, OrderFirst, OrderKeep, OrderAsset, OrderWish, OrderHere, OrderAsk, OrderDeny, OrderSet };         // OrderHere: he looks at his page, and nothing else
const int kEveryone = -1;

struct Order
{
    int kind = OrderNothing;
    int who = kEveryone;                    // the squad for OrderToSquad, else a player; kEveryone: every bot of his squad
    int job = JobNone;
    bool hasPlace = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int object = -1;                        // by its number on the network, instead of a place
    int stance = StanceFree;
    int role = -1;                          // a kit, 0..6; -1: his own choice
    int number = 0;                         // of the advice
    bool yes = false;                       // of the advice; of who is to stay
    int post = PostGuns;                    // OrderFirst
    int asset = AssetScan;                  // OrderAsset; -1: one of the mod, by its name
    std::string own;
    int follows = 0;                        // a squad that it goes along with, instead of a place; with a place: the squad it is for
    std::vector<int> notches;               // of its dials, in their order; what is not there, or -1, stands as the mod has set it
    int heading = -1;                       // degrees from north, clockwise, where it looks; -1: he has not said it
    std::vector<route::Place> way;          // of what flies along one: all of its places, and the first one is the place above
    std::string pick;                       // of a vehicle: which one, "v=ustnk_m1a2"; empty: the first one that is ready. OrderWish: the one that his squad would like; empty: any
};

namespace link {

inline bool place(const std::string& text, Order& order)
{
    float at[3] = {0.0f, 0.0f, 0.0f};
    const char* from = text.c_str();
    for (int i = 0; i < 3; ++i)
    {
        char* end = 0;
        at[i] = static_cast<float>(std::strtod(from, &end));
        if (end == from || *end != (i < 2 ? '/' : '\0') || !(at[i] > -20000.0f && at[i] < 20000.0f))
            return false;
        from = end + 1;
    }
    order.x = at[0];
    order.y = at[1];
    order.z = at[2];
    order.hasPlace = true;
    return true;
}
inline bool target(const std::string& text, Order& order)
{
    if (place(text, order))
        return true;
    int object = -1;
    if (!whole(text, object) || object < 0 || object > 0xFFFF)
        return false;
    order.object = object;
    return true;
}
// "s3"
inline bool squad(const std::string& text, int& number)
{
    if (text.size() != 2 || text[0] != 's' || text[1] < '1' || text[1] > '9')
        return false;
    number = text[1] - '0';
    return true;
}
// "1,0,2"
inline bool someone(const std::string& text, int& who)
{
    if (text == "all")
    {
        who = kEveryone;
        return true;
    }
    return whole(text, who) && who >= 0;
}

} // namespace link

// One line; false and OrderNothing for what makes no sense.
inline bool read(const std::string& line, Order& order)
{
    order = Order();
    Order next;
    const std::vector<std::string> words = link::wordsOf(line);
    const std::size_t count = words.size();
    if (count >= 1 && count <= 2 && words[0] == "here")       // with a number: the asset that he has in his hand, by its place among them, from 1 on
    {
        int holds = 0;
        if (count == 2 && (!link::whole(words[1], holds) || holds < 1 || holds > 99))
            return false;
        order.kind = OrderHere;
        order.number = holds;
        return true;
    }
    if (count < 2)
        return false;
    const std::string& what = words[0];
    bool good = false;
    if ((what == "squad" || what == "bot") && count >= 3)
    {
        next.kind = what == "squad" ? OrderToSquad : OrderToBot;
        next.job = numberOf(jobName, kJobs, words[2]);
        // "none": what was ordered before is over; follow and transport need no place.
        const bool alone = next.job == JobNone || next.job == JobFollow || next.job == JobTransport;
        good = link::whole(words[1], next.who) && next.who >= 0 && next.job >= 0 && next.job < JobCover
               && (count >= 4 ? link::target(words[3], next) : alone);
    }
    else if (what == "stance" && count >= 3)
    {
        next.kind = OrderStance;
        next.stance = numberOf(stanceName, kStances, words[2]);
        good = link::someone(words[1], next.who) && next.stance >= 0
               && (count < 4 || (next.stance == StanceMount && link::place(words[3], next)));           // into what stands there
    }
    else if (what == "role" && count >= 3)
    {
        next.kind = OrderRole;
        good = link::someone(words[1], next.who)
               && (words[2] == "free" || (link::whole(words[2], next.role) && next.role >= 0 && next.role <= 6));
    }
    else if (what == "advice" && count >= 3)
    {
        next.kind = OrderAdvice;
        next.yes = words[2] == "yes";
        good = link::whole(words[1], next.number) && (next.yes || words[2] == "no");
    }
    else if (what == "keep" && count >= 3)
    {
        next.kind = OrderKeep;
        next.yes = words[2] == "yes";
        good = link::someone(words[1], next.who) && (next.yes || words[2] == "no");
    }
    else if (what == "first")
    {
        next.kind = OrderFirst;
        next.post = numberOf(postName, kPosts, words[1]);
        good = next.post >= 0;
    }
    else if (what == "asset" && count >= 2)
    {
        next.kind = OrderAsset;
        next.asset = numberOf(assetName, kAssets, words[1]);
        if (next.asset < 0 && link::isName(words[1]))
            next.own = words[1];
        const bool dials = count >= 3 && words[count - 1].find('/') == std::string::npos && std::string("-0123456789").find(words[count - 1][0]) != std::string::npos;      // "1,0,2", the last word: a place has strokes
        std::size_t told = dials ? count - 1 : count;
        const bool picks = told >= 4 && words[told - 1].compare(0, 2, "v=") == 0;
        next.pick = picks ? words[told - 1].substr(2) : std::string();
        told -= picks ? 1 : 0;
        told -= told >= 4 && route::read(words[told - 1], next.way) ? 1 : 0;
        const bool turned = told >= 4 && words[told - 1].size() > 1 && words[told - 1][0] == 'h' && link::whole(words[told - 1].substr(1), next.heading) && next.heading >= 0 && next.heading < 360;
        told -= turned ? 1 : 0;
        good = (next.asset >= 0 || !next.own.empty()) && (told >= 3 ? link::place(words[2], next) || link::squad(words[2], next.follows) : next.asset == AssetScan)
               && (told < 4 || (next.hasPlace && link::squad(words[3], next.follows))) && (!dials || link::notches(words[count - 1], next.notches))
               && (!picks || (next.asset == AssetVehicle && drops::isVehicle(next.pick)));
    }
    else if (what == "ask" && count == 3)       // a leader, of his commander: any of the assets, by its name
    {
        next.kind = OrderAsk;
        next.asset = numberOf(assetName, kAssets, words[1]);
        if (next.asset < 0 && link::isName(words[1]))
            next.own = words[1];
        good = (next.asset >= 0 || !next.own.empty()) && link::place(words[2], next);
    }
    else if (what == "deny" && count == 3)      // the commander, to a squad that has asked for it
    {
        next.kind = OrderDeny;
        next.asset = numberOf(assetName, kAssets, words[2]);
        if (next.asset < 0 && link::isName(words[2]))
            next.own = words[2];
        good = (next.asset >= 0 || !next.own.empty()) && link::whole(words[1], next.who) && next.who > 0 && next.who < 10;
    }
    else if (what == "wish")
    {
        next.kind = OrderWish;
        next.pick = words[1] == "-" ? std::string() : words[1];
        good = next.pick.empty() || drops::isVehicle(next.pick);
    }
    else if (what == "set" && count == 3)       // a leader: how his squad would like to have what he is about to ask for
    {
        next.kind = OrderSet;
        next.asset = numberOf(assetName, kAssets, words[1]);
        if (next.asset < 0 && link::isName(words[1]))
            next.own = words[1];
        good = (next.asset >= 0 || !next.own.empty()) && (words[2] == "-" || link::notches(words[2], next.notches));
    }
    if (good)
        order = next;
    return good;
}

inline std::string write(const Order& order)
{
    // Not snprintf: Python's headers make a macro of that name.
    std::ostringstream at, who;
    at << std::fixed << std::setprecision(1);
    if (order.hasPlace)
        at << ' ' << order.x << '/' << order.y << '/' << order.z;
    else if (order.object >= 0)
        at << ' ' << order.object;
    if (order.who >= 0)
        who << order.who;
    else
        who << "all";
    std::ostringstream out;
    switch (order.kind)
    {
    case OrderToSquad: out << "squad " << order.who << ' ' << jobName(order.job) << at.str(); break;
    case OrderToBot: out << "bot " << order.who << ' ' << jobName(order.job) << at.str(); break;
    case OrderStance: out << "stance " << who.str() << ' ' << stanceName(order.stance) << (order.stance == StanceMount ? at.str() : std::string()); break;
    case OrderRole:
        out << "role " << who.str() << ' ';
        if (order.role < 0)
            out << "free";
        else
            out << order.role;
        break;
    case OrderAdvice: out << "advice " << order.number << (order.yes ? " yes" : " no"); break;
    case OrderKeep: out << "keep " << who.str() << (order.yes ? " yes" : " no"); break;
    case OrderHere:
        out << "here";
        if (order.number > 0)
            out << ' ' << order.number;
        break;
    case OrderFirst: out << "first " << postName(order.post); break;
    case OrderAsset:
        out << "asset " << (order.own.empty() ? std::string(assetName(order.asset)) : order.own) << at.str();
        if (order.follows > 0)
            out << " s" << order.follows;
        if (order.heading >= 0 && order.hasPlace)
            out << " h" << order.heading % 360;
        if (order.way.size() > 1 && order.hasPlace)
            out << ' ' << route::write(order.way);
        if (!order.pick.empty() && order.hasPlace)
            out << " v=" << order.pick;
        for (std::size_t i = 0; i < order.notches.size(); ++i)
            out << (i ? "," : " ") << order.notches[i];
        break;
    case OrderWish: out << "wish " << word(order.pick); break;
    case OrderAsk: out << "ask " << (order.own.empty() ? std::string(assetName(order.asset)) : order.own) << at.str(); break;
    case OrderDeny: out << "deny " << order.who << ' ' << (order.own.empty() ? std::string(assetName(order.asset)) : order.own); break;
    case OrderSet:
        out << "set " << (order.own.empty() ? std::string(assetName(order.asset)) : order.own) << (order.notches.empty() ? " -" : "");
        for (std::size_t i = 0; i < order.notches.size(); ++i)
            out << (i ? "," : " ") << order.notches[i];
        break;
    }
    return out.str();
}

// What an order is called in a refusal.
inline const char* orderName(int kind)
{
    static const char* const names[] = {"nothing", "squad", "bot", "stance", "role", "advice", "first", "keep", "asset", "wish", "here", "ask", "deny", "set"};
    return kind >= 0 && kind < 14 ? names[kind] : "nothing";
}

// Of a wish: which asset it was about, for he may have asked for more than one.
inline std::string refusedName(const Order& order)
{
    return order.kind != OrderAsk ? std::string(orderName(order.kind)) : order.own.empty() ? std::string(assetName(order.asset)) : order.own;
}

// ---- how many orders a player may give: `rate` a second, `most` in a row

struct Allowance
{
    double at = -1.0e9;
    float left = 8.0f;
    bool spend(double now, float rate = 4.0f, float most = 8.0f)
    {
        if (now < at)                       // the clock starts anew
        {
            at = now;
            left = most;
        }
        left = static_cast<float>(left + (now - at) * rate);
        if (!(left < most))
            left = most;
        at = now;
        if (left < 1.0f)
            return false;
        left -= 1.0f;
        return true;
    }
};

} // namespace command
} // namespace hfe
} // namespace dice
