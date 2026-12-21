// Code/Tools/BF2Editor/App/LevelNavmesh.cpp - see LevelNavmesh.h. Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "App/LevelNavmesh.h"

#include "App/EditorLevel.h"
#include "Framework/EditorLog.h"

#include "AI/AIDLL/AI/Navmesh/NavmeshWays.h"
#include "Core/SettingsRepostitory.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>

namespace bf2editor
{

using namespace dice::hfe::ai;
using dice::hfe::Vec3;

namespace
{

typedef std::chrono::steady_clock Clock;

double secondsSince(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

std::string lowered(std::string text)
{
    for (size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

std::string levelPath()
{
    std::string path = dice::hfe::settings ? dice::hfe::settings->stringGet("GLGameLevelPath", std::string()) : std::string();
    path.erase(path.find_last_not_of("/\\") + 1);
    return path + "/";
}

std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> lines;
    for (size_t from = 0; from < text.size();)
    {
        const size_t to = std::min(text.find('\n', from), text.size());
        size_t end = to;
        while (end > from && text[end - 1] == '\r')
            --end;
        lines.push_back(text.substr(from, end - from));
        from = to + 1;
    }
    return lines;
}

std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    for (size_t i = 0; i < line.size();)
    {
        const bool gap = std::isspace(static_cast<unsigned char>(line[i])) || line[i] == '"';
        size_t to = i;
        while (!gap && to < line.size() && !std::isspace(static_cast<unsigned char>(line[to])) && line[to] != '"')
            ++to;
        if (to > i)
            words.push_back(line.substr(i, to - i));
        i = gap ? i + 1 : to;
    }
    return words;
}

// What the game has run of the AI files by the time it makes the mesh: the mod's own, then the level's.
struct AiFiles
{
    NavmeshSettings* settings;
    NavmeshEdits*    edits;             // where the changes by hand go, 0 for nowhere
    float            slope;             // degrees, 0 for none named
    bool             vehicles;          // the map the aiPathfinding lines are about
    int              depth;

    void run(const std::string& path)
    {
        std::string text;
        if (depth > 8 || !EditorLevel::readText(path, text))
            return;
        ++depth;
        const std::string folder = path.substr(0, path.rfind('/') + 1);
        const std::vector<std::string> lines = linesOf(text);
        int remarks = 0;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const std::vector<std::string> words = wordsOf(lines[i]);
            const std::string first = words.empty() ? std::string() : lowered(words[0]);
            remarks = first == "beginrem" ? remarks + 1 : first == "endrem" ? std::max(0, remarks - 1) : remarks;
            if (remarks || words.size() < 2)
                continue;
            if (first == "run" || first == "include")
                run(folder + words[1]);
            else if (first == "aisettings.setnavmesh" && words.size() > 2)
                settings->set(words[1], words[2]);
            else if (edits && first.compare(0, 11, "aisettings.") == 0 && NavmeshEdits::knows(words[0].substr(11)))
            {
                std::string wrong;
                edits->add(words[0].substr(11), std::vector<std::string>(words.begin() + 1, words.end()), wrong);
            }
            else if (first == "aipathfinding.createmap" || first == "aipathfinding.setactivemap")
                vehicles = lowered(words[1]) == "vehicle";
            else if (first == "aipathfinding.map.maxslope" && vehicles)
                slope = static_cast<float>(std::atof(words[1].c_str()));
        }
        --depth;
    }
};

float across(const Vec3& a, const Vec3& b) { return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z)); }

// How far aside of the line from a to b, and how far above it.
void besideLine(const Vec3& at, const Vec3& a, const Vec3& b, float& aside, float& above)
{
    const float x = b.x - a.x, z = b.z - a.z, length = x * x + z * z;
    const float t = length > 0.0f ? std::max(0.0f, std::min(1.0f, ((at.x - a.x) * x + (at.z - a.z) * z) / length)) : 0.0f;
    const Vec3 on = {a.x + x * t, a.y + (b.y - a.y) * t, a.z + z * t};
    aside = across(at, on);
    above = at.y - on.y;
}

std::string shown(const Vec3& at)
{
    char text[96];
    std::snprintf(text, sizeof(text), "%.1f/%.1f/%.1f", at.x, at.y, at.z);
    return text;
}

std::string namesOf(int bodies)
{
    std::string names;
    for (int body = 0; body < kNavmeshBodies; ++body)
        if (bodies & (1 << body))
            names += (names.empty() ? "" : ", ") + std::string(LevelNavmesh::nameOf(body));
    return names;
}

// The same problem, whatever else has changed about it.
std::string nameOfProblem(const NavmeshProblem& problem)
{
    return problem.text.substr(0, problem.text.find(':')) + " " + shown(problem.at) + " " + LevelNavmesh::nameOf(problem.body);
}

Vec3 between(const Vec3& a, const Vec3& b)
{
    const Vec3 middle = {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f};
    return middle;
}

} // namespace

LevelNavmesh::LevelNavmesh(EditorLevel& level)
    : m_level(level)
    , m_state(NoMesh)
    , m_hasOwn(false)
    , m_meshChanged(false)
    , m_waysChanged(false)
    , m_checked(0)
    , m_done(0)
    , m_count(0)
    , m_stops(false)
    , m_finished(false)
    , m_good(false)
    , m_whole(false)
    , m_seconds(0.0)
    , m_oldChanged(false)
    , m_lastRead(0.0)
    , m_quiet(false)
{
}

LevelNavmesh::~LevelNavmesh()
{
    m_stops = true;
    if (m_thread.joinable())
        m_thread.join();
    m_worker.stop();
}

// Any thread: the log of the editor is the main one's.
void LevelNavmesh::write(const std::string& line)
{
    if (m_quiet)
        return;
    const std::lock_guard<std::mutex> hold(m_logLock);
    m_logLines.push_back(line);
}

void LevelNavmesh::flushLog()
{
    std::vector<std::string> lines;
    {
        const std::lock_guard<std::mutex> hold(m_logLock);
        lines.swap(m_logLines);
    }
    for (size_t i = 0; i < lines.size(); ++i)
        logLine(LogLevel::Info, "navmesh: %s", lines[i].c_str());
}

// ---- the mesh

void LevelNavmesh::open()
{
    std::string text;
    std::vector<std::string> wrong;
    std::vector<unsigned char> bytes;
    NavmeshEdits edits;
    if (EditorLevel::readText(levelPath() + "AI/Navmesh.ai", text))
        edits.read(text, wrong);
    want(edits);
    for (size_t i = 0; i < wrong.size(); ++i)
        logLine(LogLevel::Warning, "navmesh: AI/Navmesh.ai, %s: left out, as the game does", wrong[i].c_str());
    m_savedLines = m_wantedLines;
    m_hasOwn = m_reader.readLevelMesh(bytes);
    if (!m_wanted.empty() || m_hasOwn)
        logLine(LogLevel::Info, "navmesh: the level has %u changes by hand (AI/Navmesh.ai)%s",
                static_cast<unsigned>(m_wanted.size()), m_hasOwn ? " and a mesh of its own (AI/Navmesh.bin)" : "");
}

// The slope its makers let vehicles take: 0 when they say nothing.
float LevelNavmesh::readSettings()
{
    settings = NavmeshSettings();
    NavmeshEdits edits;
    AiFiles files = {&settings, &edits, 0.0f, false, 0};
    files.run("AI/AIDefault.ai");
    files.run(levelPath() + "AI/AI.ai");
    m_modLines = edits.text();
    files.edits = 0;
    files.run(levelPath() + "AI/Navmesh.ai");
    return navmeshSlope(0.017453292f * files.slope);
}

bool LevelNavmesh::readScene(std::string& wrong)
{
    bool good = false;
    m_level.withPlants([this, &good] { good = readLevel(m_reader); });
    if (!good)
        wrong = "the level has no ground to walk on";
    return good;
}

// As the game has them: what the AI files of the mod say for all its levels, then what the level's own says.
NavmeshEdits LevelNavmesh::all() const
{
    NavmeshEdits edits;
    std::vector<std::string> wrong;
    edits.read(m_modLines + m_wanted.text(), wrong);
    return edits;
}

std::string LevelNavmesh::keptName() const
{
    char name[64];
    std::snprintf(name, sizeof(name), "_%08x%08x.navmesh", static_cast<unsigned int>(key() >> 32), static_cast<unsigned int>(key()));
    return scene().level.map + name;
}

bool LevelNavmesh::within(const std::function<void()>& what)
{
    try
    {
        what();
        return true;
    }
    catch (const std::exception&)
    {
        m_stops = true;
        if (m_thread.joinable())
            m_thread.join();
        m_worker.stop();
        m_batch.reset();
        m_boxes.clear();
        m_lost.clear();
        std::vector<NavmeshPiece>().swap(m_pieces);
        for (int body = 0; body < kNavmeshBodies; ++body)
            m_stores[body].close();
        m_state = NoMesh;
        m_quiet = false;
        logLine(LogLevel::Error, "navmesh: there is no memory left for the mesh: it is closed. Your changes by hand are still there.");
        return false;
    }
}

bool LevelNavmesh::start(bool again, std::string& result)
{
    bool good = false;
    if (!within([&] { good = begin(again, result); }))
        result = "there is no memory left for the mesh";
    return good;
}

bool LevelNavmesh::begin(bool again, std::string& result)
{
    if (m_state == Making)
    {
        result = "the mesh is being made already";
        return false;
    }
    endBatch();
    const Clock::time_point begun = Clock::now();
    const bool had = m_state == Ready;
    NavmeshTraces before;
    if (had)
    {
        before.take(scene());
        m_oldEdits = all().text();
        m_oldMade = m_made;
        m_oldChanged = m_meshChanged;
        m_oldBoxes = m_boxes;
        addLost(m_oldBoxes);
    }
    m_state = NoMesh;
    m_boxes.clear();
    const float slope = readSettings();
    if (!readScene(result))
        return false;
    if (had)
        before.compare(scene(), m_oldBoxes);
    else
        m_pieces.clear();
    std::vector<unsigned char> bytes;
    std::vector<NavmeshPiece> pieces;
    NavmeshOwn own;
    m_hasOwn = m_reader.readLevelMesh(bytes);
    bool isOwn = m_hasOwn && !again && readOwn(bytes, own);
    if (m_hasOwn && !again && !isOwn)
        logLine(LogLevel::Warning, "navmesh: AI/Navmesh.bin is damaged, or made by another version of the editor: left out");
    if (isOwn && !prepare(slope, own))
    {
        logLine(LogLevel::Warning, "navmesh: AI/Navmesh.bin was made for another ground than this: left out");
        isOwn = false;
    }
    if (!isOwn)
        prepare(slope);
    if (settings.Dump >= 1.0f)
    {
        std::vector<unsigned char> scene;
        m_scene->pack(scene);
        m_reader.writeFile(settings.folder, m_scene->level.map + ".editor.navscene", &scene[0], static_cast<unsigned int>(scene.size()));
    }
    m_lastRead = secondsSince(begun);
    say("%u solids, %u ladders, ground %d x %d: read in %.2f s", static_cast<unsigned int>(scene().level.solids.size()),
        static_cast<unsigned int>(scene().level.ladders.size()), scene().level.ground.width, scene().level.ground.depth, m_lastRead);
    if (isOwn)
    {
        std::vector<NavmeshBox> since;
        const int others = own.traces.compare(scene(), since);
        openWith(own.pieces, own.edits);
        m_boxes.insert(m_boxes.end(), since.begin(), since.end());
        m_meshChanged = others != 0;
        m_made = "the level's own, AI/Navmesh.bin";
        if (others)
            say("%d objects and pieces of ground are not what they were when it was saved: the squares around them are made again", others);
    }
    else if (!again && settings.Keep >= 1.0f && m_reader.readFile(settings.folder, keptName(), bytes) && readNavmesh(key(), bytes, pieces)
             && fits(pieces))
    {
        openWith(pieces, std::string());
        m_meshChanged = true;
        m_made = "the one kept by the game";
    }
    else
    {
        m_done = m_count = 0;
        m_stops = m_finished = m_good = m_whole = false;
        m_new.clear();
        m_newBytes.clear();
        m_state = Making;
        const int threads = std::max(1, navmeshThreads(static_cast<int>(settings.Threads)) - 1);       // one for the editor
        const bool keeps = settings.Keep >= 1.0f;
        m_thread = std::thread([this, threads, keeps, begun]
        {
            try
            {
                const std::function<bool(int, int)> goesOn = [this](int done, int count)
                {
                    m_count = count;
                    m_done = done;
                    return !m_stops;
                };
                m_good = make(m_new, threads, goesOn, m_whole);
                if (m_good && m_whole && keeps)
                    writeNavmesh(key(), m_new, m_newBytes);
            }
            catch (const std::exception&)               // no memory left
            {
                m_good = false;
            }
            m_seconds = secondsSince(begun);
            m_finished = true;
        });
        result = "the mesh is being made";
        return true;
    }
    result = describe();
    return m_state == Ready;
}

void LevelNavmesh::cancel()
{
    m_stops = true;
}

void LevelNavmesh::openWith(std::vector<NavmeshPiece>& pieces, const std::string& hasEdits)
{
    NavmeshEdits has;
    std::vector<std::string> wrong;
    std::vector<NavmeshBox> changes;
    has.read(hasEdits, wrong);
    NavmeshModel::setEdits(has, changes);                       // they are in it
    if (!place(pieces))
    {
        logLine(LogLevel::Error, "navmesh: the mesh does not open");
        return;
    }
    m_pieces.swap(pieces);
    m_lost.clear();
    setWays([](int, bool) { return false; });
    join();
    judge();
    m_before.clear();
    for (size_t i = 0; i < problems().size(); ++i)
        m_before.insert(nameOfProblem(problems()[i]));
    changes.clear();
    NavmeshModel::setEdits(all(), changes);
    m_boxes.swap(changes);
    m_waysChanged = true;
    m_state = Ready;
    ++m_version;
}

void LevelNavmesh::addLost(std::vector<NavmeshBox>& boxes) const
{
    for (std::set<SquareOf>::const_iterator it = m_lost.begin(); it != m_lost.end(); ++it)
    {
        const NavmeshGrid grid = m_builder->gridOf(it->first);
        const Vec3 middle = {grid.originX + (it->second % grid.across + 0.5f) * grid.size, 0.0f,
                             grid.originZ + (it->second / grid.across + 0.5f) * grid.size};
        const NavmeshBox box = {middle, middle};
        boxes.push_back(box);
    }
}

bool LevelNavmesh::refresh(std::string& result)
{
    bool good = false;
    if (!within([&] { good = reread(result); }))
        result = "there is no memory left for the mesh";
    return good;
}

bool LevelNavmesh::reread(std::string& result)
{
    if (m_state != Ready)
    {
        result = m_state == Making ? "the mesh is being made" : "there is no mesh yet";
        return false;
    }
    endBatch();
    const Clock::time_point begun = Clock::now();
    NavmeshTraces before;
    before.take(scene());
    m_state = NoMesh;
    if (!readScene(result))
        return false;
    prepare(0.0f);                                              // the settings have the slope already
    if (!fits(m_pieces))
        return start(true, result);                             // another ground altogether
    std::vector<NavmeshBox> since;
    const int others = before.compare(scene(), since);
    m_boxes.insert(m_boxes.end(), since.begin(), since.end());
    addLost(m_boxes);
    m_lastRead = secondsSince(begun);
    m_meshChanged = m_meshChanged || others;
    m_waysChanged = true;                                       // a ladder may have come or gone
    m_state = Ready;
    char text[160];
    std::snprintf(text, sizeof(text), others ? "%d objects or pieces of ground have changed: the squares around them are made again (read in %.2f s)"
                  : "nothing the bots could notice has changed (%d; read in %.2f s)", others, m_lastRead);
    result = text;
    return true;
}

void LevelNavmesh::beginBatch()
{
    const std::shared_ptr<Batch> batch(new Batch);
    touch(m_boxes, batch->squares);
    m_boxes.clear();
    for (size_t i = 0; i < batch->squares.size(); ++i)
        batch->squares[i]->additions = m_additions;
    m_batch = batch;
    const int threads = std::max(1, navmeshThreads(static_cast<int>(settings.Threads)) - 1);
    batch->job = m_worker.post([this, batch, threads]
    {
        struct Ends                                             // whatever happens
        {
            Batch& batch;
            ~Ends() { batch.done = true; }
        } const ends = {*batch};
        shareOut(static_cast<int>(batch->squares.size()), threads, [this, &batch](int i) { build(*batch->squares[i]); },
                 std::function<void()>());
        m_builder->rest();
    });
    if (!m_worker.isRunning())
        m_worker.wait(batch->job);                              // no thread to be had: here and now
}

void LevelNavmesh::endBatch()
{
    if (!m_batch)
        return;
    m_worker.wait(m_batch->job);
    const std::shared_ptr<Batch> batch = m_batch;
    m_batch.reset();
    if (m_waysChanged)
        setWays([](int, bool) { return false; });
    take(batch->squares);
    for (size_t i = 0; i < batch->squares.size(); ++i)
    {
        Square& square = *batch->squares[i];
        const SquareOf which(square.layer, square.z * m_builder->gridOf(square.layer).across + square.x);
        if (square.good)
            m_lost.erase(which);
        else
            m_lost.insert(which);
        for (int body = 0; body < kNavmeshBodies && square.good; ++body)
            if (NavmeshBuilder::layerOf(body) == square.layer)
                m_pieces[body].tiles[static_cast<size_t>(square.z) * m_pieces[body].grid.across + square.x].swap(square.tiles[body]);
    }
    m_meshChanged = m_meshChanged || !batch->squares.empty();
    layWays();
}

// What leads where, the edges bots jump off as the game finds them.
void LevelNavmesh::judge()
{
    const bool quiet = m_quiet;
    m_quiet = true;
    report(false);
    m_quiet = quiet;
    leapOff(std::max(1, navmeshThreads(static_cast<int>(settings.Threads)) - 1), [] {});
    report(false);                      // a spawn point he gets down from that way is none to complain about
}

void LevelNavmesh::layWays()
{
    if (!m_waysChanged)
        return;
    m_waysChanged = false;
    setWays([](int, bool) { return false; });
    join();
    ++m_version;
}

void LevelNavmesh::update()
{
    within([this] { step(); });
    flushLog();
}

// What there was before somebody had it made anew, and gave up.
void LevelNavmesh::goBack()
{
    if (m_pieces.empty() || !fits(m_pieces))
        return;
    std::vector<NavmeshPiece> pieces;
    pieces.swap(m_pieces);
    const std::set<std::string> before = m_before;              // the changes are in this one: what they brought is still new
    openWith(pieces, m_oldEdits);
    m_before = before;
    m_boxes.insert(m_boxes.end(), m_oldBoxes.begin(), m_oldBoxes.end());
    m_made = m_oldMade;
    m_meshChanged = m_oldChanged;
}

void LevelNavmesh::step()
{
    if (m_state == Making && m_finished)
    {
        m_thread.join();
        m_state = NoMesh;
        if (m_good)
        {
            if (!m_newBytes.empty())
            {
                const bool kept = m_reader.writeFile(settings.folder, keptName(), &m_newBytes[0], static_cast<unsigned int>(m_newBytes.size()));
                say("%s: %.1f MB, %s", keptName().c_str(), m_newBytes.size() / 1048576.0, kept ? "kept for the game as well" : "NOT written");
                std::vector<unsigned char>().swap(m_newBytes);
            }
            const std::vector<NavmeshBox> missing = m_missing;
            openWith(m_new, std::string());
            m_boxes.insert(m_boxes.end(), missing.begin(), missing.end());      // once more, now that the rest is done
            m_meshChanged = true;
            char text[64];
            std::snprintf(text, sizeof(text), "made in %.1f s", m_seconds);
            m_made = text;
            say("%s", text);
        }
        else
        {
            say(m_stops ? "given up" : "the mesh could not be made");
            goBack();
        }
    }
    if (m_state == Ready)
    {
        if (m_batch && m_batch->done)
            endBatch();
        if (!m_batch)
        {
            if (!m_boxes.empty())
                beginBatch();
            else
                layWays();
        }
    }
}

bool LevelNavmesh::isBusy() const
{
    return m_state == Making || (m_state == Ready && (m_batch || !m_boxes.empty() || m_waysChanged));
}

void LevelNavmesh::finish()
{
    for (update(); isBusy(); update())
        if (m_batch)
            m_worker.wait(m_batch->job);
        else
            Sleep(2);
}

float LevelNavmesh::progress() const
{
    const int count = m_count;
    return count ? static_cast<float>(m_done) / count : 0.0f;
}

std::string LevelNavmesh::describe() const
{
    if (m_state != Ready)
        return m_state == Making ? "the mesh is being made" : "no mesh yet";
    char text[200];
    std::snprintf(text, sizeof(text), "%s; %d polygons for soldiers, %d for tanks; %u changes by hand%s", m_made.c_str(),
                  store(BodySoldier).polygons(), store(BodyTank).polygons(), static_cast<unsigned>(m_wanted.size()),
                  isBusy() ? "; squares are being made again" : "");
    return text;
}

// ---- changes by hand

void LevelNavmesh::want(const NavmeshEdits& edits)
{
    m_wanted = edits;
    m_wantedLines = edits.text();
    m_lines = linesOf(m_wantedLines);
}

std::string LevelNavmesh::wrongWith(const std::string& line) const
{
    NavmeshEdits one;
    std::vector<std::string> wrong;
    one.read("aiSettings." + line, wrong);
    if (!wrong.empty())
        return wrong[0].substr(wrong[0].find(": ") + 2);
    int bodies = 0;
    for (int body = 0; body < kNavmeshBodies && m_state == Ready && !one.ways.empty(); ++body)
        if ((one.ways[0].bodies & (1 << body)) && !store(body).areNeighbours(one.ways[0].from, one.ways[0].to))
            bodies |= 1 << body;
    return bodies ? "too long for: " + namesOf(bodies) : std::string();
}

// In the order of their lines: objects, floors, dabs, ways.
Vec3 LevelNavmesh::placeOf(const NavmeshEdits& edits, size_t rank, float& radius)
{
    Vec3 at = {0.0f, 0.0f, 0.0f};
    radius = 0.0f;
    if (rank < edits.ignored.size())
        return at;
    rank -= edits.ignored.size();
    if (rank < edits.planks.size())
    {
        radius = across(edits.planks[rank].from, edits.planks[rank].to) * 0.5f + edits.planks[rank].width;
        return between(edits.planks[rank].from, edits.planks[rank].to);
    }
    rank -= edits.planks.size();
    if (rank < edits.dabs.size())
    {
        radius = edits.dabs[rank].radius;
        return edits.dabs[rank].at;
    }
    rank -= edits.dabs.size();
    if (rank < edits.ways.size())
    {
        radius = across(edits.ways[rank].from, edits.ways[rank].to) * 0.5f + 2.0f;
        return between(edits.ways[rank].from, edits.ways[rank].to);
    }
    return at;
}

void LevelNavmesh::remove(NavmeshEdits& edits, size_t rank)
{
    if (rank < edits.ignored.size())
    {
        edits.ignored.erase(edits.ignored.begin() + rank);
        return;
    }
    rank -= edits.ignored.size();
    if (rank < edits.planks.size())
    {
        edits.planks.erase(edits.planks.begin() + rank);
        return;
    }
    rank -= edits.planks.size();
    if (rank < edits.dabs.size())
    {
        edits.dabs.erase(edits.dabs.begin() + rank);
        return;
    }
    rank -= edits.dabs.size();
    if (rank < edits.ways.size())
        edits.ways.erase(edits.ways.begin() + rank);
}

int LevelNavmesh::editAt(const NavmeshEdits& edits, const Vec3& at)
{
    const size_t planks = edits.ignored.size(), dabs = planks + edits.planks.size(), ways = dabs + edits.dabs.size();
    float aside = 0.0f, above = 0.0f;
    for (size_t i = edits.ways.size(); i-- > 0;)
    {
        besideLine(at, edits.ways[i].from, edits.ways[i].to, aside, above);
        if (aside < 1.0f && std::fabs(above) < 3.0f)
            return static_cast<int>(ways + i);
    }
    for (size_t i = edits.dabs.size(); i-- > 0;)
        if (edits.dabs[i].covers(at.x, at.y, at.z))
            return static_cast<int>(dabs + i);
    for (size_t i = edits.planks.size(); i-- > 0;)
    {
        besideLine(at, edits.planks[i].from, edits.planks[i].to, aside, above);
        if (aside < edits.planks[i].width * 0.5f + 0.2f && std::fabs(above) < 3.0f)
            return static_cast<int>(planks + i);
    }
    return -1;
}

void LevelNavmesh::setEdits(const NavmeshEdits& edits)
{
    // Through their lines: what is laid here is what the game will read.
    NavmeshEdits next;
    std::vector<std::string> wrong;
    next.read(edits.text(), wrong);
    const bool ways = !next.ways.empty() || !m_wanted.ways.empty();
    want(next);
    if (m_state != Ready)
        return;
    within([this, ways]
    {
        std::vector<NavmeshBox> changes;
        NavmeshModel::setEdits(all(), changes);
        m_boxes.insert(m_boxes.end(), changes.begin(), changes.end());
        m_waysChanged = m_waysChanged || ways;
    });
}

bool LevelNavmesh::changedSinceSave() const
{
    return m_wantedLines != m_savedLines || (m_hasOwn && m_meshChanged && m_state == Ready);
}

// ---- checking

const std::vector<NavmeshIssue>& LevelNavmesh::check()
{
    m_issues.clear();
    within([this]
    {
        finish();
        if (m_state == Ready && look(m_issues))
            m_checked = version();
    });
    return m_issues;
}

std::string LevelNavmesh::lostSquares() const
{
    return (m_lost.size() == 1 ? std::string("a square") : std::to_string(m_lost.size()) + " squares")
         + " of the mesh could not be made again, most likely for want of memory: press Update to try once more";
}

bool LevelNavmesh::look(std::vector<NavmeshIssue>& issues)
{
    m_quiet = true;
    judge();
    m_quiet = false;
    // One line to each place, with everybody it concerns.
    std::map<std::string, size_t> known;
    for (size_t i = 0; i < problems().size(); ++i)
    {
        const NavmeshProblem& problem = problems()[i];
        const std::string key = problem.text.substr(0, problem.text.find(':')) + shown(problem.at);
        const std::map<std::string, size_t>::const_iterator same = known.find(key);
        const bool isNew = !m_before.count(nameOfProblem(problem));
        if (same != known.end())
        {
            issues[same->second].text += std::string(", ") + nameOf(problem.body);
            issues[same->second].isNew = issues[same->second].isNew || isNew;
            continue;
        }
        NavmeshIssue issue;
        issue.at = problem.at;
        issue.isNew = isNew;
        issue.text = problem.text + " - not reached by: " + nameOf(problem.body);
        known[key] = issues.size();
        issues.push_back(issue);
    }
    // Changes that do nothing.
    const auto idle = [&issues](const Vec3& at, const std::string& text, bool isPlaced = true)
    {
        NavmeshIssue issue;
        issue.at = at;
        issue.isNew = true;
        issue.isPlaced = isPlaced;
        issue.text = text;
        issues.push_back(issue);
    };
    if (!m_lost.empty())
    {
        const SquareOf& one = *m_lost.begin();
        const NavmeshGrid grid = m_builder->gridOf(one.first);
        Vec3 middle = {grid.originX + (one.second % grid.across + 0.5f) * grid.size, 0.0f, grid.originZ + (one.second / grid.across + 0.5f) * grid.size};
        middle.y = scene().groundAt(middle.x, middle.z);
        idle(middle, lostSquares() + ". What you changed there is not in the mesh yet.");
    }
    const auto floorNear = [this](const Vec3& at, float reach, unsigned char bodies, NavmeshSpot& spot, int& body)
    {
        for (body = 0; body < kNavmeshBodies; ++body)
            if ((bodies & (1 << body)) && store(body).find(at, reach, reach + 3.0f, reach + 3.0f, -1, spot))
                return true;
        return false;
    };
    NavmeshSpot spot;
    int body = 0;
    for (size_t i = 0; i < m_wanted.ignored.size(); ++i)
    {
        const std::vector<NavmeshSolid>& solids = scene().level.solids;
        bool there = false;
        for (size_t j = 0; j < solids.size() && !there; ++j)
            there = lowered(solids[j].name) == m_wanted.ignored[i].name;
        if (!there)
            idle(Vec3::getZero(), "ignored object " + m_wanted.ignored[i].name + ": the level has no object of that name", false);
    }
    for (size_t i = 0; i < m_wanted.planks.size(); ++i)
    {
        const NavmeshPlank& plank = m_wanted.planks[i];
        const Vec3 middle = between(plank.from, plank.to);
        if (!floorNear(middle, 0.5f, plank.bodies, spot, body))
        {
            idle(middle, "floor at " + shown(middle) + ": nobody fits on it (something stands over it, or it is closed there)");
            continue;
        }
        const float length = across(plank.from, plank.to), out = m_builder->radiusOf(body) + 0.3f;
        for (int end = 0; end < 2; ++end)
        {
            const Vec3 &a = end ? plank.to : plank.from, &b = end ? plank.from : plank.to;
            const Vec3 beyond = {a.x + (a.x - b.x) / length * out, a.y, a.z + (a.z - b.z) / length * out};
            NavmeshSpot there;
            if (!store(body).find(beyond, 1.0f, 1.0f, 1.0f, -1, there))
                idle(a, "floor that ends at " + shown(a) + ": there is nothing to go on to from there");
            else if (store(body).zoneOf(there.polygon) != store(body).zoneOf(spot.polygon))
                idle(a, "floor that ends at " + shown(a) + ": nobody gets from there to the ground beyond it (too high a step, or too low)");
        }
    }
    for (size_t i = 0; i < m_wanted.dabs.size(); ++i)
    {
        const NavmeshDab& dab = m_wanted.dabs[i];
        if (dab.kind != NavmeshDab::Close && !floorNear(dab.at, dab.radius, dab.bodies, spot, body))
            idle(dab.at, std::string(dab.kind == NavmeshDab::Open ? "opened" : "to be avoided") + " at " + shown(dab.at)
                 + ": there is no floor for them there");
    }
    // The level's own come after those of the mod. One for everybody is good as soon as somebody can take it.
    const std::vector<NavmeshAddedWay>& ways = edits().ways;
    for (size_t i = ways.size() - std::min(ways.size(), m_wanted.ways.size()); i < ways.size(); ++i)
    {
        const NavmeshAddedWay& way = ways[i];
        int back = 0;
        const int there = servedBy(i, back), left = way.bodies & ~there, stuck = way.bothWays ? there & ~back : 0;
        const std::string name = "way from " + shown(way.from) + " to " + shown(way.to) + ": ";
        if (!there || (left && way.bodies != kAllBodies))
            idle(way.from, name + "there is no floor at one of its ends, or it is too long, for: " + namesOf(there ? left : way.bodies));
        if (stuck)
            idle(way.from, name + "it does not lead back for: " + namesOf(stuck));
    }
    std::stable_sort(issues.begin(), issues.end(), [](const NavmeshIssue& a, const NavmeshIssue& b) { return a.isNew && !b.isNew; });
    return true;
}

const NavmeshTrial& LevelNavmesh::tryWay(int body, const Vec3& from, const Vec3& to)
{
    m_trial = NavmeshTrial();
    m_trial.from = from;
    m_trial.to = to;
    m_trial.text = "there is no mesh yet";
    within([&]
    {
        finish();
        if (m_state == Ready)
            seek(body, from, to);
    });
    return m_trial;
}

void LevelNavmesh::seek(int body, const Vec3& from, const Vec3& to)
{
    NavmeshTrial& trial = m_trial;
    const NavmeshStore& mesh = store(body);
    NavmeshSpot first, last;
    if (!mesh.find(from, 2.0f, 2.0f, 3.0f, -1, first) || !mesh.find(to, 2.0f, 2.0f, 3.0f, -1, last))
    {
        trial.text = std::string("no way: there is no floor for a ") + nameOf(body) + (mesh.find(from, 2.0f, 2.0f, 3.0f, -1, first)
                     ? " where it ends" : " where it begins");
        return;
    }
    NavmeshWays ways;
    ways.open(mesh, body, m_builder->radiusOf(body), 0, 1);
    std::vector<WayPoint> points;
    NavmeshWays::Answer answer = NavmeshWays::Searching;
    for (int i = 0; i < 600 && answer == NavmeshWays::Searching; ++i)
    {
        answer = ways.ask(1, first.at, last.at, points);
        ways.update();
    }
    ways.close();
    char text[256];
    if (answer != NavmeshWays::Found)
    {
        const int here = mesh.zoneOf(first.polygon), there = mesh.zoneOf(last.polygon);
        if (here == there)
            std::snprintf(text, sizeof(text), "no way for a %s", nameOf(body));
        else
            std::snprintf(text, sizeof(text), "no way for a %s: it begins on a place of %.0f m2 and ends on another, of %.0f m2", nameOf(body),
                          mesh.areaOfZone(here), mesh.areaOfZone(there));
        trial.text = text;
        return;
    }
    float length = 0.0f;
    int ladders = 0, jumps = 0, falls = 0, leaps = 0, swims = 0;
    for (size_t i = 0; i < points.size(); ++i)
    {
        const NavmeshTrial::Point point = {points[i].at, points[i].crossing};
        trial.points.push_back(point);
        if (i)
            length += std::sqrt(std::pow(across(points[i - 1].at, points[i].at), 2.0f) + std::pow(points[i].at.y - points[i - 1].at.y, 2.0f));
        ladders += points[i].crossing == CrossLadder;
        jumps += points[i].crossing == CrossJump;
        falls += points[i].crossing == CrossFall;
        leaps += points[i].crossing == CrossLeap;
        swims += points[i].crossing == CrossSwim;
    }
    int used = std::snprintf(text, sizeof(text), "%s: %.0f m", nameOf(body), length);
    const struct { int count; const char* one; const char* many; } named[] =
        {{ladders, "ladder", "ladders"}, {jumps, "jump", "jumps"}, {falls, "drop", "drops"},
         {leaps, "leap off an edge", "leaps off an edge"}};
    for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); ++i)
        if (named[i].count)
            used += std::snprintf(text + used, sizeof(text) - used, ", %d %s", named[i].count, named[i].count == 1 ? named[i].one : named[i].many);
    if (swims)
        std::snprintf(text + used, sizeof(text) - used, ", partly swimming");
    trial.text = text;
}

// ---- saving

bool LevelNavmesh::files(const std::string& oldLines, std::string& lines, std::string& mesh, std::string& wrong)
{
    bool good = false;
    if (!within([&] { good = write(oldLines, lines, mesh, wrong); }))
        wrong = "there is no memory left to put it together";
    return good;
}

bool LevelNavmesh::write(const std::string& oldLines, std::string& lines, std::string& mesh, std::string& wrong)
{
    finish();
    lines = m_wanted.rewrite(oldLines);
    mesh.clear();
    NavmeshEdits again;
    std::vector<std::string> left;
    again.read(lines, left);
    if (!left.empty() || again.text() != m_wanted.text())
    {
        wrong = "the game would not read the changes back as they are" + (left.empty() ? std::string() : " (" + left[0] + ")");
        return false;
    }
    if (m_state != Ready)
        return true;
    if (!m_lost.empty())
    {
        wrong = lostSquares();
        return false;
    }
    std::vector<unsigned char> bytes;
    NavmeshOwn own, back;
    own.shape = settings.shape();
    own.edits = all().text();
    own.traces.take(scene());
    struct Lends                                                // tens of megabytes: no second copy of them
    {
        std::vector<NavmeshPiece> &mine, &there;
        Lends(std::vector<NavmeshPiece>& a, std::vector<NavmeshPiece>& b) : mine(a), there(b) { mine.swap(there); }
        ~Lends() { mine.swap(there); }
    };
    {
        const Lends lends(m_pieces, own.pieces);
        writeOwn(own, bytes);
    }
    if (!readOwn(bytes, back) || back.edits != own.edits || back.shape != own.shape)
    {
        wrong = "the mesh does not read back";
        return false;
    }
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        const NavmeshPiece& piece = back.pieces[body];
        NavmeshStore trial;
        bool good = piece.body == static_cast<unsigned int>(body) && trial.open(piece.grid, settings.VehicleStep)
                 && piece.tiles.size() == static_cast<size_t>(piece.grid.count());
        for (size_t i = 0; i < piece.tiles.size() && good; ++i)
            good = piece.tiles[i].empty() || trial.put(static_cast<int>(i) % piece.grid.across, static_cast<int>(i) / piece.grid.across, piece.tiles[i]);
        if (good)
        {
            trial.setJoins(store(body).joins());
            trial.join();
            good = trial.tiles() == store(body).tiles() && trial.polygons() == store(body).polygons() && trial.zones() == store(body).zones();
        }
        if (!good)
        {
            wrong = std::string("the mesh for a ") + nameOf(body) + " does not open the way the game opens it";
            return false;
        }
    }
    mesh.assign(reinterpret_cast<const char*>(&bytes[0]), bytes.size());
    return true;
}

void LevelNavmesh::markSaved(bool withMesh)
{
    m_savedLines = m_wantedLines;
    if (!withMesh)
        return;
    m_hasOwn = true;
    m_meshChanged = false;
}

} // namespace bf2editor
