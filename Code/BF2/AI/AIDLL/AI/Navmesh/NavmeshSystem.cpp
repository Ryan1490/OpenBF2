// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshSystem.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../../Core/GameLogs.h"
#include "../Main/AISettings.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "NavmeshLeaps.h"
#include "NavmeshOwn.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const char* const kKinds[kNavmeshKinds] = {"scenery", "flags", "weapons", "destructibles", "other things", "parked vehicles", "wrecks"};
const double kNoteEvery = 30.0;
const double kFirstSquare = 0.3, kNextSquare = 0.02;   // seconds from a change to the first square made again, and from one to the next

typedef std::chrono::steady_clock Clock;

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

double secondsSince(const Clock::time_point& from)
{
    return std::chrono::duration<double>(Clock::now() - from).count();
}

double gameTime()
{
    const IBFTimer* const timer = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    return timer ? timer->getGameTime() : 0.0;
}

// The library starts anew with each level: the environment has the name of the log this process writes, once it has begun it. A server
// that prepares levels has given its processes the name of theirs: a game may be played meanwhile, and write its own.
std::FILE* openLog()
{
    const char* const name = "OPENBF2_NAVMESH_LOG";
    const char* const given = std::getenv(name);
    if (given && *given)
        return std::fopen(given, "a");
#ifdef _WIN32
    _putenv_s(name, "Navmesh.log");
#else
    setenv(name, "Navmesh.log", 1);
#endif
    return std::fopen("Navmesh.log", "w");
}

// How steep a slope the makers of the level let its vehicles take: the aiPathfinding.map.maxSlope of its AI files, which is
// set in degrees and read in radians. 0 when they say nothing.
float slopeOfLevel()
{
    IAIPathfindingSetup* const setup = IAIPathfindingSetup::instance;
    if (!setup)
        return 0.0f;
    const std::string active = setup->getActiveMap();
    setup->setActiveMap("Vehicle");
    const IAIPathfindingSetup::IMapContainer* const vehicle = setup->getActiveMapContainer();
    const float slope = vehicle ? navmeshSlope(static_cast<float>(vehicle->getMaxSlope())) : 0.0f;
    setup->setActiveMap(active);
    return slope;
}

} // namespace

NavmeshSystem& NavmeshSystem::instance()
{
    static NavmeshSystem system;
    return system;
}

NavmeshSystem::NavmeshSystem()
    : m_advanced(false), m_ready(false), m_tried(false), m_goesOn(false), m_prepares(false), m_talks(false), m_saidMaking(false), m_edited(false), m_vehicles(0),
      m_nextLook(0.0), m_nextNote(0.0), m_saidThings(false),
      m_shown(0.0f), m_shownBody(BodySoldier), m_tries(4), m_edges(2), m_climbed(0), m_missed(0), m_brushed(0), m_trapped(0), m_leapt(0), m_held(0), m_refused(),
      m_saidRefused(-1000.0), m_looks(0), m_changes(0), m_remade(0), m_lookTime(0.0), m_longestLook(0.0), m_waited(0.0), m_log(0)
{
}

void NavmeshSystem::show(float distance, const std::string& body)
{
    m_shown = std::max(0.0f, std::min(distance, 300.0f));
    for (int i = 0; i < kNavmeshBodies; ++i)
        if (body == nameOf(i))
            m_shownBody = i;
    if (IAISettingsModifier* const ai = static_cast<IAISettingsModifier*>(CommonSingletonServer::m_iaiSettingsModifier))
        ai->setDraw(m_shown > 0.0f);
}

void NavmeshSystem::draw()
{
    const IAIObjectEnvironment* const environment =
        static_cast<const IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment);
    Vec3 eye;
    if (m_ready && m_shown > 0.0f && environment && environment->getLocalPlayerPosition(eye))
        m_view.draw(m_stores[m_shownBody], zoneOfFlags(m_shownBody), m_version, eye, m_shown);
}

// Not at once: an .ai file is run while its level is still being loaded.
void NavmeshSystem::prepareRotation(const std::vector<std::string>& named)
{
    m_prepares = m_talks = true;
    m_named = named;
}

void NavmeshSystem::select(const std::string& name)
{
    const char first = name.empty() ? 'l' : static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
    const bool known = first == 'a' || first == 'l';
    m_talks = m_talks || !known || (first == 'a' && m_tried);
    if (known)
        m_advanced = first == 'a';
    else
        say("aiSettings.navigationSystem: Legacy or Advanced, not %s", name.c_str());
    if (known && m_advanced && m_tried && !m_ready)
        say("navigationSystem Advanced: from the next level on");       // making it now would stop the game for seconds
}

void NavmeshSystem::set(const std::string& name, const std::string& value)
{
    const std::string low = lower(name);
    if (low == "generate" || low == "keep")
        m_saidMaking = true;
    if (settings.set(name, value))
        return;
    if (low == "layers")
        say("aiSettings.setNavmesh Layers %s: left out. soldier, jeep, armour, tank, boat, vehicles, all, or several as in soldier+jeep+tank",
            value.c_str());
    else
        say("aiSettings.setNavmesh: no setting named %s", name.c_str());
}

void NavmeshSystem::edit(const std::string& command, const std::vector<std::string>& values)
{
    std::string wrong, line = command;
    for (std::size_t i = 0; i < values.size(); ++i)
        line += " " + values[i];
    if (m_lines.add(command, values, wrong))
        m_edited = m_ready;
    else
        say("aiSettings.%s: left out. %s", line.c_str(), wrong.c_str());
}

// The AI files are run before it is known which mesh the level goes by.
void NavmeshSystem::write(const std::string& line)
{
    if (!m_tried)
        m_early.push_back(line);
    else if (m_talks && settings.Log >= 1.0f)
        put(line);
}

void NavmeshSystem::put(const std::string& line)
{
    if (!m_log)
        m_log = openLog();
    std::FILE* const out = static_cast<std::FILE*>(m_log);
    if (!logHasRoom(out))
        return;
    std::fprintf(out, "[%8.2f] %s", gameTime(), line.c_str());
    endLogLine(out);
}

void NavmeshSystem::stop()
{
    m_worker.stop();
    m_orders.clear();
    if (m_ready)
        note();
    m_ready = false;
    for (int body = 0; body < kNavmeshBodies; ++body)
        m_ways[body].close();
    if (m_log)
        std::fclose(static_cast<std::FILE*>(m_log));
    m_log = 0;
    // Where the library outlives the level, the next one begins as the first did: its own files say what it is made with.
    settings = NavmeshSettings();
    m_advanced = m_tried = m_goesOn = m_prepares = m_talks = m_edited = m_saidMaking = false;
    m_early.clear();
    m_lines.clear();
}

// The ways of the level's file, and the ladders but for the ends nobody gets onto.
void NavmeshSystem::layWays()
{
    pause();
    setWays([this](int ladder, bool up) { return m_tries.isOut(ladder, up); }, [this](int edge) { return m_edges.isOut(edge, false); });
    join();
    resume();
    ++m_version;
    shutSpawns();
}

void NavmeshSystem::shutSpawns()
{
    m_shut.clear();
    for (std::size_t i = 0; i < m_apart.size(); ++i)
        if (isTrap(m_apart[i]))
            m_shut.push_back(m_apart[i]);
}

void NavmeshSystem::climbs(int ladder, bool up, bool good)
{
    if (!m_ready)
        return;
    ++(ladder < 0 ? m_brushed : good ? m_climbed : m_missed);
    if (ladder < 0)
        return;
    const bool changes = m_tries.tried(ladder, up, good, gameTime());
    const NavmeshLadder& there = m_scene->level.ladders[ladder];
    if (settings.Log >= 2.0f)
        say("ladder %d at %.1f/%.1f: somebody %s it %s", ladder, there.foot.x, there.foot.z, good ? "gets onto" : "cannot get onto",
            up ? "upwards" : "downwards");
    if (!changes)
        return;
    layWays();
    if (!good)
        say("ladder %d at %.1f/%.1f, from %.1f to %.1f: nobody gets onto it %s, left out for a while", ladder, there.foot.x, there.foot.z,
            there.foot.y, there.top.y, up ? "from its foot" : "from its top");
}

int NavmeshSystem::hang(const std::vector<NavmeshJoin>& ways)
{
    if (!m_ready)
        return 0;
    const Clock::time_point start = Clock::now();
    m_hung = ways;
    layWays();
    const NavmeshStore& store = m_stores[BodySoldier];
    int laid = 0;
    for (std::size_t i = store.joins().size() - ways.size(); i < store.joins().size(); ++i)
        laid += store.laid(i) > 0;
    say("%u ropes and lines hang, %d of them are ways now, laid in %.2f ms", static_cast<unsigned int>(ways.size()), laid, secondsSince(start) * 1000.0);
    return laid;
}

void NavmeshSystem::leaps(const Vec3& from, const Vec3& down, bool good)
{
    if (!m_ready)
        return;
    ++(good ? m_leapt : m_held);
    if (settings.Log >= 2.0f)
        say("edge at %.1f/%.1f/%.1f down to %.1f/%.1f/%.1f: somebody %s", from.x, from.y, from.z, down.x, down.y, down.z,
            good ? "jumps off it" : "does not get off it");
    const auto apart = [](const Vec3& a, const Vec3& b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z); };
    int edge = -1;
    float least = 2.0f;                                 // it comes down a little aside where its square was made again
    for (std::size_t i = 0; i < m_leaps.size(); ++i)
        if (apart(m_leaps[i].from, from) < 5.0f && apart(m_leaps[i].to, down) < least)
        {
            edge = static_cast<int>(i);
            least = apart(m_leaps[i].to, down);
        }
    if (edge < 0 || !m_edges.tried(edge, false, good, gameTime()))
        return;                                         // laid by hand: it stays
    const Vec3& there = m_leaps[edge].from;
    if (!good)
        say("edge at %.1f/%.1f/%.1f: nobody gets off it, left out for a while", there.x, there.y, there.z);
    layWays();
}

float NavmeshSystem::leapsOver(const Vec3& at, const Vec3& along, float& metres) const
{
    return ai::leapsOver(*m_scene, *m_additions, at, along, metres);
}

void NavmeshSystem::noWay(unsigned int who, const Vec3& from, const Vec3& to)
{
    const double time = gameTime();
    const float x = to.x - m_refused.x, y = to.y - m_refused.y, z = to.z - m_refused.z;
    if (settings.Log < 2.0f || (x * x + y * y + z * z < 4.0f && time >= m_saidRefused && time < m_saidRefused + 10.0))
        return;
    m_refused = to;
    m_saidRefused = time;
    say("bot %u at %.1f/%.1f/%.1f: no way to %.1f/%.1f/%.1f", who, from.x, from.y, from.z, to.x, to.y, to.z);
}

// None of the homes lies on the same zone or across the water, and no step down leads to one of theirs.
bool NavmeshSystem::isTrap(const Vec3& at) const
{
    const NavmeshStore& store = m_stores[BodySoldier];
    bool outside = false;
    const int coast = m_ways[BodySoldier].coastUnder(at, outside);
    if (outside)
        return false;                   // he finds back by himself, and the engine does not wait for long
    NavmeshSpot here;
    const std::vector<int> beyond = m_ways[BodySoldier].under(at, here) ? store.beyond(store.zoneOf(here.polygon)) : std::vector<int>();
    std::vector<int> others;
    for (std::size_t i = 0; i < m_homes.size(); ++i)
    {
        NavmeshSpot home;
        if (!store.find(m_homes[i].at, m_homes[i].reach, 2.0f, 4.0f, -1, home))
            continue;
        if (coast >= 0 && store.coastOf(home.polygon) == coast)
            return false;
        const int other = store.zoneOf(home.polygon);
        for (std::size_t j = 0; j < beyond.size(); ++j)
            if (beyond[j] == other || (store.coastOfZone(other) >= 0 && store.coastOfZone(beyond[j]) == store.coastOfZone(other)))
                return false;
        if (std::find(others.begin(), others.end(), other) == others.end())
            others.push_back(other);
    }
    for (std::size_t i = 0; i < others.size(); ++i)
        if (m_ways[BodySoldier].steps(at, others[i]))
            return false;
    return !others.empty();
}

bool NavmeshSystem::isShut(const Vec3& spawnPoint) const
{
    for (std::size_t i = 0; m_advanced && m_ready && settings.ShutSpawns >= 1.0f && i < m_shut.size(); ++i)
        if (std::fabs(m_shut[i].x - spawnPoint.x) + std::fabs(m_shut[i].y - spawnPoint.y) + std::fabs(m_shut[i].z - spawnPoint.z) < 0.1f)
            return true;
    return false;
}

void NavmeshSystem::trapped(unsigned int who, const Vec3& at)
{
    ++m_trapped;
    if (settings.Log >= 2.0f)
        say("bot %u at %.1f/%.1f/%.1f: nothing leads out of there, he starts again", who, at.x, at.y, at.z);
}

void NavmeshSystem::close()
{
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        m_ways[body].close();
        m_stores[body].close();
    }
    m_builder.reset();
    m_scene.reset();
    m_said.clear();
    m_ready = false;
}

void NavmeshSystem::levelLoaded()
{
    m_tried = true;
    const IAIObjectEnvironment* const environment =
        static_cast<const IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment);
    m_world = environment ? environment->getNavmeshWorld() : 0;
    if (!m_world)
        return;
    m_goesOn = m_world->isPreparing();
    m_talks = m_talks || m_advanced || m_goesOn;
    for (std::size_t i = 0; i < m_early.size(); ++i)
        write(m_early[i]);
    m_early.clear();
    if (!m_advanced && !m_goesOn)
        return;
    m_result = NavmeshPrepared();
    if (settings.Generate >= 1.0f && !m_goesOn && !m_world->makesMeshes())
    {
        settings.Generate = settings.Keep = 0.0f;
        say("setNavmesh Generate 1 is for the tools: a match makes no mesh");
    }
    try
    {
        load();
    }
    catch (const std::exception&)
    {
        close();
        say("no memory left for the navigation mesh: the level goes on with the shipped one");
        if (m_result.state == NavmeshPrepared::Failed)
            m_result.note = "no memory left";
    }
    if (m_goesOn)
        m_world->prepared(m_result);
}

int NavmeshSystem::threadsFor(int body) const
{
    const int threads = static_cast<int>(settings.SearchThreads);
    return body == BodySoldier ? threads : std::min(threads, 1);        // there are never many of them
}

// The level's own mesh, AIPathFinding/Navmesh.bin. Whatever there is about that file, the level has a mesh: the one kept for it, or a new one.
bool NavmeshSystem::readOwnMesh(float slope, NavmeshOwn& own, double& size)
{
    bool good = false;
    try
    {
        std::vector<unsigned char> bytes;
        if (!m_world->readLevelMesh(bytes))
            return false;
        m_world->breathe();
        size = bytes.size() / 1048576.0;
        good = readOwn(bytes, own);
        m_world->breathe();
    }
    catch (const std::exception&) {}                // too large for the memory there is
    if (!good)
        say("the level's AIPathFinding/Navmesh.bin is damaged, or made by another version of the editor: it is left out");
    else if (!prepare(slope, own))
        say("the level's AIPathFinding/Navmesh.bin was made for another ground than this: it is left out");
    else
        return true;
    return false;
}

void NavmeshSystem::fail(const std::string& why)
{
    m_result.state = NavmeshPrepared::Failed;
    m_result.note = why;
    say("the level gets no mesh of its own: %s", why.c_str());
}

bool NavmeshSystem::makeAll(std::vector<NavmeshPiece>& pieces, int threads, bool& whole)
{
    const std::function<bool(int, int)> goesOn = [this](int done, int count)
    {
        m_world->progress(done, count);
        m_world->breathe();
        return true;
    };
    goesOn(0, 1);
    const bool made = make(pieces, threads, goesOn, whole);
    m_world->progress(0, 0);
    return made;
}

bool NavmeshSystem::makeOwnMesh(std::vector<NavmeshPiece>& pieces, int threads)
{
    const Clock::time_point start = Clock::now();
    bool whole = true;
    if (!makeAll(pieces, threads, whole) || !whole)
    {
        fail("squares of it could not be made, most likely for want of memory");
        return false;
    }
    std::vector<NavmeshBox> changes;
    setEdits(m_lines, changes);
    std::vector<unsigned char> file;
    std::string note, before;
    if (m_lines.empty() && m_world->readLevelMesh(file))
    {
        NavmeshOwn old;
        if (readOwn(file, old) && !old.edits.empty())
            before = "the mesh before this one had changes by hand that AI/Navmesh.ai does not have: they are not in the new one; ";
    }
    if (!layEdits(pieces, changes, threads, [this] { m_world->breathe(); }))
    {
        fail("squares with changes by hand in them could not be made");
        return false;
    }
    if (!pack(pieces, m_lines, false, file, note) || !m_world->writeLevelMesh(file, note))
    {
        fail(note);
        return false;
    }
    m_result.state = NavmeshPrepared::Written;
    m_result.seconds = secondsSince(start);
    m_result.bytes = static_cast<unsigned int>(file.size());
    note = before + note;
    m_result.note = note;
    say("the level's own mesh is written, AIPathFinding/Navmesh.bin: %.1f MB, %u changes by hand in it, made in %.2f s on %d threads",
        file.size() / 1048576.0, static_cast<unsigned int>(m_lines.size()), m_result.seconds, threads);
    if (!note.empty())
        say("%s", note.c_str());
    return true;
}

void NavmeshSystem::load()
{
    const int threads = navmeshThreads(static_cast<int>(settings.Threads));
    m_world->breathe();                             // here and below, in between what takes a tenth of a second: the loading page goes on
    Clock::time_point start = Clock::now();
    if (!readLevel(*m_world))
    {
        say("%s has no ground to walk on", m_scene->level.map.c_str());
        m_result.note = "it has no ground to walk on";
        return;
    }
    const NavmeshLevel& level = m_scene->level;
    if (m_world->runLevelFile() || !m_lines.empty())
        say("changed by hand, in the level's AI/Navmesh.ai: %u places closed, opened or to be avoided, %u floors laid, %u ways added, %u objects left out",
            static_cast<unsigned int>(m_lines.dabs.size()), static_cast<unsigned int>(m_lines.planks.size()),
            static_cast<unsigned int>(m_lines.ways.size()), static_cast<unsigned int>(m_lines.ignored.size()));
    std::vector<unsigned char> bytes;
    NavmeshOwn own;
    double size = 0.0;
    const float slope = slopeOfLevel();
    NavmeshSettings given = settings;
    if (slope > 0.0f)
        given.VehicleSlope = std::min(given.VehicleSlope, slope);
    const bool isOwn = !(m_goesOn && m_world->isNamed()) && readOwnMesh(slope, own, size);
    if (!isOwn)
        prepare(slope);
    if (isOwn)
        m_result.state = NavmeshPrepared::Kept;
    // Whatever the engine does not have that way by itself: only this level's files can have said so.
    if (!m_saidMaking)
        given.Generate = given.Keep = 0.0f;
    const std::string said = given.unlike(NavmeshSettings(), true);
    say("settings of its AI files: %s", said.empty() ? "none, all as the engine has them" : said.c_str());
    if (settings.Dump >= 1.0f)
    {
        m_scene->pack(bytes);
        m_world->writeFile(settings.folder, level.map + ".navscene", &bytes[0], static_cast<unsigned int>(bytes.size()));
    }
    std::vector<unsigned char>().swap(bytes);
    char name[64];
    std::sprintf(name, "_%08x%08x.navmesh", static_cast<unsigned int>(key() >> 32), static_cast<unsigned int>(key()));
    std::size_t faces = 0;
    for (std::size_t i = 0; i < level.solids.size(); ++i)
        if (level.solids[i].soldier >= 0)
            faces += level.shapes[level.solids[i].soldier].materials.size();
    say("%s: ground %d x %d, %.1f m apart; %u solids of %u shapes, %u faces; %u ladders; read in %.2f s", level.map.c_str(),
        level.ground.width, level.ground.depth, level.ground.step, static_cast<unsigned int>(level.solids.size()),
        static_cast<unsigned int>(level.shapes.size()), static_cast<unsigned int>(faces),
        static_cast<unsigned int>(level.ladders.size()), secondsSince(start));
    say("vehicles take slopes of %.0f degrees at most%s", std::atan(settings.VehicleSlope) * 57.29578f,
        slope == settings.VehicleSlope ? ", as the AI files of the level have it" : "");

    start = Clock::now();
    const std::string file = level.map + name;
    std::vector<NavmeshPiece> pieces;
    std::vector<NavmeshBox> changes;
    if (isOwn)
    {
        pieces.swap(own.pieces);
        NavmeshEdits has;
        std::vector<std::string> wrong;
        std::vector<NavmeshBox> since;
        has.read(own.edits, wrong);
        setEdits(has, since);                           // they are in it
        since.clear();
        say("the level's own mesh, AIPathFinding/Navmesh.bin: %.1f MB, %u changes by hand in it", size, static_cast<unsigned int>(has.size()));
        const std::string now = given.unlike(settings, false);
        if (!now.empty())
            say("the AI files of the level now ask for another one: %s. It stays what it is until it is made again", now.c_str());
        const int others = own.traces.compare(*m_scene, since);
        if (others)
            say("%d objects and pieces of ground are not what they were when it was saved: %s", others, settings.Generate >= 1.0f
                ? "the squares around them are made again" : "it stays what it is (setNavmesh Generate 0)");
        if (settings.Generate >= 1.0f)
            changes.swap(since);
    }
    else if (m_goesOn)
    {
        if (!makeOwnMesh(pieces, threads))
            return;
    }
    else if (settings.Keep >= 1.0f && m_world->readFile(settings.folder, file, bytes) && readNavmesh(key(), bytes, pieces)
             && fits(pieces))
        say("%s: %.1f MB, read in %.2f s", file.c_str(), bytes.size() / 1048576.0, secondsSince(start));
    else if (settings.Generate < 1.0f)
    {
        say("%s has no navigation mesh of its own (AIPathFinding/Navmesh.bin), and none is made while the game loads (setNavmesh Generate 0): bots go "
            "by the shipped one", level.map.c_str());
        say("to give it one: tools\\navmesh_cartes.cmd, or the editor");
        return;
    }
    else
    {
        bool whole = true;
        if (!makeAll(pieces, threads, whole))
        {
            say("no navigation mesh: the level goes on with the shipped one");
            return;
        }
        say("made in %.2f s on %d threads", secondsSince(start), threads);
        if (settings.Keep >= 1.0f && !whole)
            say("%s: not kept, the next loading makes it again", file.c_str());
        else if (settings.Keep >= 1.0f)
        {
            start = Clock::now();
            bool kept = false;
            try
            {
                writeNavmesh(key(), pieces, bytes);
                kept = m_world->writeFile(settings.folder, file, &bytes[0], static_cast<unsigned int>(bytes.size()));
            }
            catch (const std::bad_alloc&) {}            // the level has its mesh all the same
            say("%s: %.1f MB, %s in %.2f s", file.c_str(), bytes.size() / 1048576.0, kept ? "written" : "NOT written", secondsSince(start));
        }
    }
    std::vector<unsigned char>().swap(bytes);
    setEdits(m_lines, changes);
    m_edited = false;
    m_world->breathe();

    start = Clock::now();
    if (!place(pieces))
    {
        close();
        say("the mesh does not go into the game: the level goes on with the shipped one");
        return;
    }
    const double placed = secondsSince(start);
    m_world->breathe();

    // The running layer: its combat area, and what it puts on the ground.
    start = Clock::now();
    readLimits();
    std::vector<NavmeshBox> things;
    if (settings.Follow >= 1.0f)
        look(gameTime(), things);
    changes.insert(changes.end(), things.begin(), things.end());
    Squares squares;
    limit(squares);
    m_world->breathe();
    touch(changes, squares);
    for (std::size_t i = 0; i < squares.size(); ++i)
        squares[i]->additions = m_additions;
    shareOut(static_cast<int>(squares.size()), threads, [&](int i) { build(*squares[i]); }, [this] { m_world->breathe(); });
    m_builder->rest();
    setWays([](int, bool) { return false; });
    m_world->breathe();
    join();
    m_world->breathe();
    take(squares);
    sayThings("");
    say("%u squares made again in %.2f s; the rest placed in %.2f s", static_cast<unsigned int>(squares.size()), secondsSince(start), placed);
    for (int kind = 0; kind < kNavmeshKinds; ++kind)
        m_counts[kind].came = m_counts[kind].went = 0;
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        m_ways[body].open(m_stores[body], body, m_builder->radiusOf(body), threadsFor(body), static_cast<int>(settings.SearchesPerFrame));
        m_world->breathe();
    }
    m_ready = true;
    report(true);
    unreached(m_result.flags, m_result.vehicles);
    m_world->breathe();
    leapOff(threads, [this] { m_world->breathe(); });
    shutSpawns();
    if (!m_shut.empty())
        say("%u spawn points nothing leads away from, whose flag has others: bots %s", static_cast<unsigned int>(m_shut.size()),
            settings.ShutSpawns >= 1.0f ? "leave them alone" : "come up there all the same (setNavmesh ShutSpawns 0)");
}

void NavmeshSystem::sayThings(const char* when)
{
    say("put there by the running layer%s: %d flags, %d weapons, %d destructibles, %d vehicles, %d wrecks, %d other things%s", when,
        m_counts[KindFlag].there, m_counts[KindGun].there, m_counts[KindDestructible].there, m_counts[KindVehicle].there,
        m_counts[KindWreck].there, m_counts[KindThing].there, settings.Follow >= 1.0f ? "" : " (setNavmesh Follow 0)");
}

void NavmeshSystem::pause()
{
    for (int body = 0; body < kNavmeshBodies; ++body)
        m_ways[body].rest();
}

void NavmeshSystem::resume()
{
    for (int body = 0; body < kNavmeshBodies; ++body)
        if (m_ways[body].isOpen())
            m_ways[body].changed();
}

const std::vector<NavmeshVehicle>& NavmeshSystem::vehicles()
{
    static const std::vector<NavmeshVehicle> none;
    if (!m_vehicles && m_world)
    {
        m_vehicles = &m_world->vehicles();
        for (std::size_t i = 0; i < m_vehicles->size(); ++i)
        {
            const NavmeshVehicle& one = (*m_vehicles)[i];
            if (one.navmesh.empty() || !m_said.insert(one.name).second)
                continue;
            if (bodyNamed(one.navmesh) < 0)
                say("%s: aiTemplatePlugIn.navmesh %s: no such mesh (Jeep, Armour, Tank or Boat), its width decides", one.name.c_str(),
                    one.navmesh.c_str());
            else
                say("%s goes by the mesh of the %s, as its .ai file says", one.name.c_str(), nameOf(bodyNamed(one.navmesh)));
        }
    }
    return m_vehicles ? *m_vehicles : none;
}

const std::vector<NavmeshSupply>& NavmeshSystem::supplies()
{
    static const std::vector<NavmeshSupply> none;
    return m_world ? m_world->supplies() : none;
}

const NavmeshVehicle* NavmeshSystem::vehicle(unsigned int object)
{
    const std::vector<NavmeshVehicle>& all = vehicles();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].object == object)
            return &all[i];
    return 0;
}

int NavmeshSystem::bodyOf(const NavmeshVehicle& vehicle) const
{
    const int said = vehicle.navmesh.empty() ? -1 : bodyNamed(vehicle.navmesh);
    if (said >= 0 && (vehicle.sails || vehicle.wheels || vehicle.tracked))
        return navmeshBodyFor(said, settings.layers);   // aiTemplatePlugIn.navmesh in its .ai file
    if (vehicle.sails)
        return navmeshBodyFor(BodyBoat, settings.layers);
    if (!vehicle.wheels && !vehicle.tracked)
        return -1;
    const float half = std::max(std::fabs(vehicle.low.x), std::fabs(vehicle.high.x)) - 0.05f;       // a hand's breadth is in the mesh
    // As the mesh was made, whatever has been set since.
    return navmeshBodyFor(half <= m_builder->radiusOf(BodyJeep) ? BodyJeep : half <= m_builder->radiusOf(BodyArmour) ? BodyArmour : BodyTank,
                          settings.layers);
}

void NavmeshSystem::update()
{
    try
    {
        step();
    }
    catch (const std::exception&)
    {
        m_worker.stop();
        m_orders.clear();
        close();
        say("no memory left for the navigation mesh: the level goes on with the shipped one");
    }
}

void NavmeshSystem::step()
{
    m_vehicles = 0;
    if (m_goesOn)
    {
        m_goesOn = false;
        if (!m_world->goOn())
            say("the rotation is ready");
    }
    if (m_prepares && m_world)
    {
        m_prepares = false;
        const int levels = m_world->prepareRotation(m_named);
        if (levels > 0)
            say("preparing the rotation: %d levels", levels);
        else if (!m_world->isPreparing())
            say(levels < 0 ? "the rotation has no level for co-operative play" : "the rotation is ready");
    }
    if (!m_ready)
        return;
    const double now = gameTime();
    for (int body = 0; body < kNavmeshBodies; ++body)
        m_ways[body].update(now);
    const bool ladders = m_tries.update(now), edges = m_edges.update(now);
    if (ladders || edges)
        layWays();
    Squares due;
    for (; !m_orders.empty() && (now >= m_orders.front().due || now < m_orders.front().asked); m_orders.pop_front())
    {
        const Clock::time_point start = Clock::now();
        m_worker.wait(m_orders.front().job);            // done long since, unless the processor has too much to do
        m_waited += secondsSince(start) * 1000.0;
        due.push_back(m_orders.front().square);
    }
    if (!due.empty())
    {
        const Clock::time_point start = Clock::now();
        take(due);
        if (m_orders.empty())
            m_builder->rest();
        if (settings.Log >= 2.0f)
            say("%u squares placed in %.2f ms, %u to come", static_cast<unsigned int>(due.size()), secondsSince(start) * 1000.0,
                static_cast<unsigned int>(m_orders.size()));
    }
    if (m_orders.empty() && now >= m_nextNote)
    {
        if (m_nextNote > 0.0)
            note();
        m_nextNote = now + kNoteEvery;
    }
    if (!m_orders.empty())
        return;
    std::vector<NavmeshBox> changes;
    if (m_edited)
    {
        m_edited = false;
        setEdits(m_lines, changes);
        layWays();
        say("%u changes by hand now", static_cast<unsigned int>(m_lines.size()));
        order(changes, now);
        return;
    }
    if (settings.Follow < 1.0f && !hasThings())
        return;
    // Each second until all of it is there, however seldom later on.
    const double every = isSettled(now) ? settings.LookEvery : std::min(settings.LookEvery, 1.0f);
    if (now < m_nextLook && now > m_nextLook - 10.0 * every)
        return;
    m_nextLook = now + every;
    const Clock::time_point start = Clock::now();
    const bool changed = look(now, changes);
    const double took = secondsSince(start) * 1000.0;
    ++m_looks;
    m_lookTime += took;
    m_longestLook = std::max(m_longestLook, took);
    if (!m_saidThings && isSettled(now))
    {
        m_saidThings = true;
        sayThings(", now that all of it is there");
    }
    if (!changed)
        return;
    ++m_changes;
    order(changes, now);
}

// Makes the squares around these again while the game goes on.
void NavmeshSystem::order(const std::vector<NavmeshBox>& changes, double now)
{
    Squares squares;
    touch(changes, squares);
    m_remade += static_cast<int>(squares.size());
    if (settings.Log >= 2.0f)
        say("%u squares to make again", static_cast<unsigned int>(squares.size()));
    for (std::size_t i = 0; i < squares.size(); ++i)
    {
        const std::shared_ptr<Square> square = squares[i];
        square->additions = m_additions;
        const Order order = {square, m_worker.post([this, square] { build(*square); }), now, now + kFirstSquare + i * kNextSquare};
        m_orders.push_back(order);
    }
}

// What following the map has cost since the last one.
void NavmeshSystem::note()
{
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        const NavmeshWaysStats ways = m_ways[body].stats;
        m_ways[body].stats = NavmeshWaysStats();
        if (!ways.asked && !ways.drives)
            continue;
        if (ways.drives)
            say("stretches driven by the %ss: %d looked for, %d of them lead nowhere; %.2f ms each, %.2f at worst", nameOf(body),
                ways.drives, ways.stuck, ways.driving / 1000.0 / ways.drives, ways.worstDriving / 1000.0);
        const int searched = std::max(1, ways.found + ways.none - ways.repeated);
        say("ways of the %ss: %d asked, %d found, %d not, %d of them asked again at once; %.0f polygons and %.2f ms each, %.2f at worst, on %d threads; the game waited %.2f ms for them",
            nameOf(body), ways.asked, ways.found, ways.none, ways.repeated, static_cast<double>(ways.polygons) / searched,
            ways.microseconds / 1000.0 / searched, ways.worst / 1000.0, threadsFor(body), ways.waited / 1000.0);
    }
    if (m_climbed + m_missed + m_brushed)
        say("ladders: %d times somebody got onto one, %d times not, %d times without meaning to", m_climbed, m_missed, m_brushed);
    if (m_leapt + m_held)
        say("edges: %d times somebody jumped off one, %d times not", m_leapt, m_held);
    if (m_trapped)
        say("%d times somebody started again: nothing led out of where he was", m_trapped);
    m_climbed = m_missed = m_brushed = m_trapped = m_leapt = m_held = 0;
    std::string came;
    for (int kind = 0; kind < kNavmeshKinds; ++kind)
    {
        char text[96];
        std::sprintf(text, "%s%s %d more, %d fewer", came.empty() ? "" : "; ", kKinds[kind], m_counts[kind].came, m_counts[kind].went);
        if (m_counts[kind].came + m_counts[kind].went)
            came += text;
        m_counts[kind].came = m_counts[kind].went = 0;
    }
    if (!came.empty())
        say("what stands there: %s; %d squares made again", came.c_str(), m_remade);
    if (m_looks && settings.Log >= 2.0f)
        say("%d looks at what stands on the map: %.2f ms each, %.2f at worst; %d changes, %d squares made again, which the game "
            "waited %.2f ms for", m_looks, m_lookTime / m_looks, m_longestLook, m_changes, m_remade, m_waited);
    if (settings.Dump >= 1.0f)
        dump();
    m_looks = m_changes = m_remade = 0;
    m_lookTime = m_longestLook = m_waited = 0.0;
}

// The mesh as it stands, for a look at it outside the game.
void NavmeshSystem::dump()
{
    std::vector<NavmeshPiece> pieces(kNavmeshBodies);
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        pieces[body].body = static_cast<unsigned int>(body);
        pieces[body].grid = m_stores[body].grid();
        pieces[body].tiles.resize(pieces[body].grid.count());
        for (int i = 0; i < pieces[body].grid.count(); ++i)
            m_stores[body].get(i % pieces[body].grid.across, i / pieces[body].grid.across, pieces[body].tiles[i]);
    }
    std::vector<unsigned char> bytes;
    writeNavmesh(0, pieces, bytes);
    m_world->writeFile(settings.folder, m_scene->level.map + ".navlayer", &bytes[0], static_cast<unsigned int>(bytes.size()));
}

} // namespace ai
} // namespace hfe
} // namespace dice
