// The bots' navigation mesh in the edit session (App/LevelNavmesh): the EditorNavmesh.* commands, its tools, the changes by hand
// as undoable edits - each the whole list of changes before and after it - and the save. Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "App/EditSession.h"

#include "App/EditorLevel.h"
#include "App/LevelDocument.h"
#include "App/LevelNavmesh.h"
#include "App/NavmeshPicture.h"
#include "Framework/EditorLog.h"
#include "Framework/ObjectLibrary.h"

#include "Core/SettingsRepostitory.h"
#include "Game/NavmeshPreparation.h"
#include "IO/File/FileManager.h"
#include "IO/File/ZipArchive.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace bf2editor
{

using dice::hfe::Vec3;
using namespace dice::hfe::ai;

namespace
{

const char* const kToolNames[NavmeshTool::kKinds] = {"0", "close", "open", "avoid", "floor", "way", "try", "ignore", "erase"};
const char* const kApplyEdit = "EditorNavmesh.applyEdit";
const double kAtOnce = 0.3;                         // seconds of reading the level nobody minds after an edit
const unsigned long long kCalm = 400;               // milliseconds without one before

std::string lowered(std::string text)
{
    for (size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

bool toFloat(const std::string& text, float& value)
{
    char* end = 0;
    const double parsed = std::strtod(text.c_str(), &end);
    if (text.empty() || *end)
        return false;
    value = static_cast<float>(parsed);
    return true;
}

bool toPlace(const std::string& text, Vec3& at)
{
    const size_t first = text.find('/'), second = first == std::string::npos ? first : text.find('/', first + 1);
    return second != std::string::npos && toFloat(text.substr(0, first), at.x)
        && toFloat(text.substr(first + 1, second - first - 1), at.y) && toFloat(text.substr(second + 1), at.z);
}

int bodyNamed(const std::string& name)
{
    for (int body = 0; body < kNavmeshBodies; ++body)
        if (lowered(name) == LevelNavmesh::nameOf(body))
            return body;
    return -1;
}

std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    for (size_t i = 0; i < line.size();)
    {
        const size_t from = line.find_first_not_of(" \t\r\n\"", i);
        if (from == std::string::npos)
            break;
        i = std::min(line.find_first_of(" \t\r\n\"", from), line.size());
        words.push_back(line.substr(from, i - from));
    }
    return words;
}

bool isFolder(const std::string& path)
{
    const DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool isFile(const std::string& path)
{
    const DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// Whether one of the level's archives holds it: the game reads it there, whatever lies beside them.
bool isArchived(const std::string& path)
{
    namespace io = dice::hfe::io;
    std::vector<io::IArchive*>* const archives = io::fileManager ? io::fileManager->findArchives(path.substr(0, path.rfind('/') + 1)) : 0;
    for (size_t i = 0; archives && i < archives->size(); ++i)
        if ((*archives)[i]->fileExists(path))
            return true;
    return false;
}

std::string counted(size_t count, const char* one, const char* many)
{
    return std::to_string(count) + " " + (count == 1 ? one : many);
}

} // namespace

const char* navmeshToolName(NavmeshTool::Kind kind)
{
    return kToolNames[kind];
}

void EditSession::openNavmesh()
{
    m_navmeshEdits.clear();
    m_navmesh->open();
}

bool EditSession::noticeOtherEdits()
{
    const unsigned others = m_history.changes() - m_navmeshApplied;
    const bool isNew = others != m_navmeshOthers;
    m_navmeshOthers = others;
    return isNew;
}

void EditSession::followNavmesh()
{
    if (noticeOtherEdits() && m_navmesh->state() != LevelNavmesh::NoMesh)
    {
        m_navmeshStale = true;
        m_navmeshStaleSince = GetTickCount64();
    }
    if (m_navmeshStale && m_navmesh->state() == LevelNavmesh::Ready && (m_navmeshTool.shown >= 0 || navmeshToolActive())
        && !m_navmeshStroking && m_navmesh->lastRead() < kAtOnce && GetTickCount64() - m_navmeshStaleSince > kCalm)
        freshenNavmesh();
}

// For whoever asks something of the mesh as well: it is that of the level as it stands.
void EditSession::freshenNavmesh()
{
    if (noticeOtherEdits())
        m_navmeshStale = true;
    if (!m_navmeshStale)
        return;
    m_navmesh->finish();
    m_navmeshStale = false;
    if (m_navmesh->state() != LevelNavmesh::Ready)
        return;
    std::string result;
    m_navmesh->leaveOut(m_preview);
    if (!m_navmesh->refresh(result))
        logLine(LogLevel::Warning, "navmesh: %s", result.c_str());
}

const std::vector<NavmeshIssue>& EditSession::checkNavmesh()
{
    freshenNavmesh();
    return m_navmesh->check();
}

bool EditSession::changedWhatIsPacked() const
{
    const std::string mesh = kApplyEdit, weather = "EditorLevelSettings.apply weather.";
    for (size_t i = 0; i < m_history.position(); ++i)
    {
        const std::string& script = m_history.entries()[i].doScript;
        if (script.compare(0, mesh.size(), mesh) != 0 && script.compare(0, weather.size(), weather) != 0)
            return true;
    }
    return false;
}

// The level's folder on disk. One whose objects are packed in archives has it as well: the two files lie beside them.
std::string EditSession::folderOnDisk() const
{
    if (m_document && !m_document->levelDirectory().empty())
        return m_document->levelDirectory();
    std::string mod = dice::hfe::settings ? dice::hfe::settings->stringGet("GSModDirectory", std::string()) : std::string();
    mod.erase(mod.find_last_not_of("/\\") + 1);
    const std::string folder = mod + "/Levels/" + m_level.name() + "/";
    return !mod.empty() && !m_level.name().empty() && isFolder(folder) ? folder : std::string();
}

// ---- the tool

void EditSession::setNavmeshTool(NavmeshTool::Kind kind)
{
    endNavmeshStroke();
    // One tool has the mouse at a time.
    if (kind != NavmeshTool::None)
    {
        std::string ignored;
        if (m_terrainTool)
            setTerrainToolActive(false);
        if (m_brushTool)
            setBrushToolActive(false);
        if (m_undergrowthTool)
            setUndergrowthToolActive(false);
        if (m_roadTool)
            setRoadTool(false, ignored);
    }
    m_navmeshTool.kind = kind;
}

bool EditSession::navmeshStroke(const std::vector<Vec3>& places, bool everything)
{
    if (!m_navmeshTool.isDragged() || m_navmesh->state() != LevelNavmesh::Ready)
        return false;
    if (!m_navmeshStroking)
    {
        m_navmeshStroking = true;
        m_navmeshDabs = 0;
        m_navmeshBefore = m_navmesh->wanted();
    }
    NavmeshEdits edits = m_navmesh->wanted();
    const size_t had = m_navmeshDabs;
    const float apart = m_navmeshTool.spacing();
    for (size_t i = 0; i < places.size(); ++i)
    {
        const Vec3& at = places[i];
        if (m_navmeshTool.kind == NavmeshTool::Erase)
        {
            for (int rank = LevelNavmesh::editAt(edits, at); rank >= 0; rank = everything ? LevelNavmesh::editAt(edits, at) : -1)
            {
                LevelNavmesh::remove(edits, static_cast<size_t>(rank));
                ++m_navmeshDabs;
            }
            continue;
        }
        const float x = at.x - m_navmeshLast.x, y = at.y - m_navmeshLast.y, z = at.z - m_navmeshLast.z;
        if (m_navmeshDabs && x * x + y * y + z * z < apart * apart)
            continue;
        char line[160];
        if (m_navmeshTool.kind == NavmeshTool::Avoid)
            std::snprintf(line, sizeof(line), "avoidNavmesh %.2f/%.2f/%.2f %.2f %d %s", at.x, at.y, at.z, m_navmeshTool.radius,
                          m_navmeshTool.times, m_navmeshTool.bodies.c_str());
        else
            std::snprintf(line, sizeof(line), "%s %.2f/%.2f/%.2f %.2f %s",
                          m_navmeshTool.kind == NavmeshTool::Close ? "closeNavmesh" : "openNavmesh", at.x, at.y, at.z, m_navmeshTool.radius,
                          m_navmeshTool.bodies.c_str());
        std::string wrong;
        if (!addNavmeshLine(edits, line, wrong))
        {
            logLine(LogLevel::Warning, "navmesh: %s", wrong.c_str());
            break;
        }
        m_navmeshLast = at;
        ++m_navmeshDabs;
    }
    if (m_navmeshDabs != had)
        m_navmesh->setEdits(edits);
    return true;
}

void EditSession::endNavmeshStroke()
{
    if (!m_navmeshStroking)
        return;
    m_navmeshStroking = false;
    if (!m_navmeshDabs)
        return;
    const char* const what = m_navmeshTool.kind == NavmeshTool::Close ? "Close" : m_navmeshTool.kind == NavmeshTool::Open ? "Open" : "Avoid";
    const std::string label = m_navmeshTool.kind == NavmeshTool::Erase
                            ? "Navigation mesh: take away " + counted(m_navmeshDabs, "change", "changes")
                            : std::string(what) + " the navigation mesh (" + counted(m_navmeshDabs, "dab", "dabs") + ")";
    std::string result;
    if (!recordNavmeshEdit(m_navmeshBefore, m_navmesh->wanted(), label, result))
        logLine(LogLevel::Warning, "navmesh: %s", result.c_str());
}

// ---- edits

bool EditSession::addNavmeshLine(NavmeshEdits& edits, const std::string& line, std::string& wrong)
{
    std::vector<std::string> words = wordsOf(line);
    if (words.empty())
    {
        wrong = "nothing to add";
        return false;
    }
    const std::string prefix = "aisettings.";
    std::string command = words[0];
    if (lowered(command).compare(0, prefix.size(), prefix) == 0)
        command.erase(0, prefix.size());
    words.erase(words.begin());
    if (edits.add(command, words, wrong))
        return true;
    wrong = command + ": " + wrong;
    return false;
}

bool EditSession::recordNavmeshEdit(const NavmeshEdits& before, const NavmeshEdits& after, const std::string& label, std::string& result)
{
    const int id = m_nextNavmeshEdit++;
    m_navmeshEdits[id] = std::make_pair(before, after);
    HistoryEntry entry;
    entry.label = label;
    entry.doScript = kApplyEdit + (" " + std::to_string(id)) + " after\n";
    entry.undoScript = kApplyEdit + (" " + std::to_string(id)) + " before\n";
    if (!m_history.execute(entry, result))
    {
        m_navmeshEdits.erase(id);
        return false;
    }
    logLine(LogLevel::Info, "edit: %s", label.c_str());
    result.clear();
    return true;
}

bool EditSession::navmeshCommand(const std::string& method, const std::vector<std::string>& args, std::string& result)
{
    const std::string m = lowered(method);
    const auto arg = [&args](size_t i) { return i < args.size() ? args[i] : std::string(); };
    result.clear();
    if (m == "applyedit")
    {
        const std::map<int, std::pair<NavmeshEdits, NavmeshEdits> >::const_iterator found = m_navmeshEdits.find(std::atoi(arg(0).c_str()));
        if (found == m_navmeshEdits.end() || (arg(1) != "before" && arg(1) != "after"))
        {
            result = "no such change of the navigation mesh (EditorNavmesh.applyEdit <id> <before|after>)";
            return false;
        }
        ++m_navmeshApplied;
        m_navmesh->setEdits(arg(1) == "after" ? found->second.second : found->second.first);
        return true;
    }
    if (m == "prepare")                                         // other levels than this one: a server does it
    {
        namespace navmesh = dice::hfe::navmesh;
        if (lowered(arg(0)) == "stop")
        {
            navmesh::stop();
            result = "it stops: the levels that are done have theirs";
            return true;
        }
        if (!arg(0).empty())
        {
            if (!navmesh::start(arg(0), result))
                return false;
            result = "a server makes them, one level after the other (EditorNavmesh.prepare tells how far it is)";
            return true;
        }
        navmesh::Progress progress;
        if (!navmesh::look(progress))
            result = "nothing has been prepared yet (EditorNavmesh.prepare all | <level>[,<level>...] | stop)";
        for (size_t i = 0; i < progress.levels.size(); ++i)
            result += (result.empty() ? "" : "\n") + navmesh::describe(progress.levels[i]);
        return true;
    }
    if (!m_level.isOpen())
    {
        result = "no level is open";
        return false;
    }
    if (m != "set")                                             // the wheel changes the size of a brush while it paints
        endNavmeshStroke();                                     // whatever else is asked for comes after the stroke
    m_navmesh->leaveOut(m_preview);

    // ---- the mesh ----
    if (m == "make")
    {
        const bool again = lowered(arg(0)) == "again";
        if (!arg(0).empty() && !again)
        {
            result = "EditorNavmesh.make [again]";
            return false;
        }
        if (m_navmeshTool.shown < 0)
            m_navmeshTool.shown = BodySoldier;
        if (!m_navmesh->start(again, result))
            return false;
        noticeOtherEdits();
        m_navmeshStale = false;
        return true;
    }
    if (m == "cancel")
    {
        m_navmesh->cancel();
        return true;
    }
    if (m == "update")
    {
        if (!m_navmesh->refresh(result))
            return false;
        noticeOtherEdits();
        m_navmeshStale = false;
        return true;
    }
    if (m == "finish")
    {
        m_navmesh->finish();
        result = m_navmesh->describe();
        return m_navmesh->state() == LevelNavmesh::Ready;
    }
    if (m == "info")
    {
        result = m_navmesh->describe();
        if (m_navmeshTool.shown >= 0)
            result += std::string("; the view shows the ") + LevelNavmesh::nameOf(m_navmeshTool.shown) + "'s, "
                    + std::to_string(m_navmeshPicture->triangles()) + " triangles within " + formatConsoleFloat(m_navmeshTool.distance) + " m";
        return true;
    }

    // ---- the view and its tool ----
    if (m == "show")
    {
        const int body = bodyNamed(arg(0));
        if (body < 0 && arg(0) != "0")
        {
            result = "EditorNavmesh.show <soldier|jeep|armour|tank|boat|0>";
            return false;
        }
        m_navmeshTool.shown = body;
        return true;
    }
    if (m == "tool")
    {
        const std::string name = lowered(arg(0));
        for (int kind = 0; kind < NavmeshTool::kKinds; ++kind)
            if (name == kToolNames[kind])
            {
                setNavmeshTool(static_cast<NavmeshTool::Kind>(kind));
                return true;
            }
        result = "EditorNavmesh.tool <close|open|avoid|floor|way|try|ignore|erase|0>";
        return false;
    }
    if (m == "set")
        return setNavmeshValue(lowered(arg(0)), arg(1), result);

    // ---- changes by hand ----
    if (m == "edits")
    {
        const std::vector<std::string>& lines = m_navmesh->editLines();
        for (size_t i = 0; i < lines.size(); ++i)
            result += (i ? "\n" : "") + std::to_string(i) + ": " + lines[i];
        if (lines.empty())
            result = "no changes by hand";
        return true;
    }
    if (m == "add")
    {
        NavmeshEdits edits = m_navmesh->wanted();
        if (!addNavmeshLine(edits, arg(0), result))
            return false;
        std::string label = arg(0);
        label.erase(std::remove(label.begin(), label.end(), '"'), label.end());
        return recordNavmeshEdit(m_navmesh->wanted(), edits, "Navigation mesh: " + label, result);
    }
    if (m == "remove")
    {
        const std::vector<std::string> lines = m_navmesh->editLines();
        char* end = 0;
        const long rank = std::strtol(arg(0).c_str(), &end, 10);
        if (arg(0).empty() || *end || rank < 0 || static_cast<size_t>(rank) >= lines.size())
        {
            result = "no change number " + arg(0) + " (EditorNavmesh.edits lists them)";
            return false;
        }
        NavmeshEdits edits = m_navmesh->wanted();
        LevelNavmesh::remove(edits, static_cast<size_t>(rank));
        return recordNavmeshEdit(m_navmesh->wanted(), edits, "Navigation mesh: take away " + lines[static_cast<size_t>(rank)], result);
    }
    if (m == "clear")
    {
        if (m_navmesh->wanted().empty())
            return true;
        return recordNavmeshEdit(m_navmesh->wanted(), NavmeshEdits(), "Navigation mesh: take away every change", result);
    }

    // ---- checking and saving ----
    if (m == "check")
    {
        const std::vector<NavmeshIssue>& issues = checkNavmesh();
        if (m_navmesh->state() != LevelNavmesh::Ready)
        {
            result = "there is no mesh yet (EditorNavmesh.make)";
            return false;
        }
        size_t fresh = 0;
        for (size_t i = 0; i < issues.size(); ++i)
            fresh += issues[i].isNew;
        result = counted(fresh, "new warning, ", "new warnings, ") + std::to_string(issues.size() - fresh) + " known before";
        for (size_t i = 0; i < issues.size(); ++i)
            result += std::string(issues[i].isNew ? "\nNEW " : "\n") + issues[i].text;
        return true;
    }
    if (m == "try")
    {
        Vec3 from, to;
        const int body = arg(2).empty() ? std::max(0, m_navmeshTool.shown) : bodyNamed(arg(2));
        if (!toPlace(arg(0), from) || !toPlace(arg(1), to) || body < 0)
        {
            result = "EditorNavmesh.try <x/y/z> <x/y/z> [soldier|jeep|armour|tank|boat]";
            return false;
        }
        freshenNavmesh();
        result = m_navmesh->tryWay(body, from, to).text;
        return true;
    }
    if (m == "save")
        return saveNavmesh(result);
    result = "no such command: EditorNavmesh." + method;
    return false;
}

bool EditSession::setNavmeshValue(const std::string& name, const std::string& value, std::string& result)
{
    float number = 0.0f;
    const bool isNumber = toFloat(value, number);
    const auto within = [&](float& out, float least, float most)
    {
        if (!isNumber)
        {
            result = "a number is needed, not " + value;
            return false;
        }
        out = std::max(least, std::min(most, number));
        return true;
    };
    if (name == "radius")
        return within(m_navmeshTool.radius, 0.25f, 50.0f);
    if (name == "width")
        return within(m_navmeshTool.width, 0.6f, 50.0f);
    if (name == "distance")
        return within(m_navmeshTool.distance, 20.0f, 600.0f);
    if (name == "times" && isNumber && (number == 2.0f || number == 4.0f || number == 8.0f))
    {
        m_navmeshTool.times = static_cast<int>(number);
        return true;
    }
    if (name == "bodies" && navmeshBodies(value))
    {
        m_navmeshTool.bodies = lowered(value);
        return true;
    }
    const std::string word = lowered(value);
    if (name == "crossing" && (word == "walk" || word == "jump" || word == "fall"))
    {
        m_navmeshTool.crossing = word;
        return true;
    }
    if (name == "bothways" && (value == "0" || value == "1"))
    {
        m_navmeshTool.bothWays = value == "1";
        return true;
    }
    result = "EditorNavmesh.set <radius|width|distance <metres>> | <times 2|4|8> | <bodies soldier|jeep|armour|tank|boat|vehicles|all> | "
             "<crossing walk|jump|fall> | <bothWays 0|1>";
    return false;
}

void EditSession::planNavmesh(SavePlan& plan, bool force)
{
    endNavmeshStroke();
    m_plannedMesh = 0;
    // Looking at the level for it takes seconds on a large one: only when a mesh is to be saved.
    if (m_navmesh->state() == LevelNavmesh::Ready && (force || m_navmesh->hasOwnMesh() || m_navmesh->changedSinceSave()))
    {
        freshenNavmesh();
        if (m_navmesh->state() == LevelNavmesh::Ready)
            m_navmesh->finish();
    }
    const bool making = m_navmesh->state() == LevelNavmesh::Making;
    if (!force && !m_navmesh->changedSinceSave() && !(making && m_navmesh->hasOwnMesh()))
        return;
    SavePart& part = plan.part("navigation mesh");
    if (making)
    {
        part.refuse("the navigation mesh is NOT saved: it is being made - save once more when it is there");
        return;
    }
    const std::string folder = folderOnDisk();
    const std::string inGame = (dice::hfe::settings ? dice::hfe::settings->stringGet("GSLevelDirectory", "Levels/") : std::string("Levels/"))
                             + m_level.name() + "/AI/Navmesh";
    const std::string lines = folder + "AI/Navmesh.ai", mesh = folder + "AIPathFinding/Navmesh.bin";
    if (folder.empty())
    {
        part.refuse("the navigation mesh is NOT saved: the level has no folder of its own in this mod");
        return;
    }
    if (isArchived(inGame + ".ai"))                             // a mesh beside the archives counts before one inside
    {
        part.refuse("the navigation mesh is NOT saved: the level's archive has an AI/Navmesh.ai of its own, which the game reads first - "
                    "take it out of the archive, or extract the level");
        return;
    }
    std::string old, error;
    if (isFile(lines) && !ObjectLibrary::readTextFile(lines, old, error))
    {
        part.refuse("the navigation mesh is NOT saved: " + error);
        return;
    }
    std::string newLines, newMesh, wrong;
    if (!m_navmesh->files(old, newLines, newMesh, wrong))
    {
        part.refuse("the navigation mesh is NOT saved: " + wrong);
        return;
    }
    m_plannedMesh = m_navmesh->version();
    if (!newLines.empty() || !old.empty())
        part.add(lines, newLines);
    const bool withMesh = !newMesh.empty();
    if (withMesh)
        part.add(mesh, newMesh);
    const size_t changes = m_navmesh->wanted().size();
    const double size = newMesh.size() / 1048576.0;
    part.onWritten([this, withMesh]
    {
        m_navmesh->markSaved(withMesh);
        if ((!m_document || (!m_document->isOpen() && !m_document->settingsChanged())) && !changedWhatIsPacked())
            m_history.markSaved();
    });
    part.onReport([folder, changes, withMesh, size](const SavePart& saved)
    {
        char text[400];
        if (!saved.changed())
            return std::string("the navigation mesh is saved as it is already");
        std::snprintf(text, sizeof(text), withMesh ? "navigation mesh saved: %u changes by hand (%sAI/Navmesh.ai) and the mesh, %.1f MB (AIPathFinding/Navmesh.bin)"
                      : "navigation mesh: %u changes by hand saved (%sAI/Navmesh.ai); no mesh was made, so none is saved",
                      static_cast<unsigned>(changes), folder.c_str(), size);
        return std::string(text);
    });
}

bool EditSession::saveNavmesh(std::string& result)
{
    SavePlan plan;
    planNavmesh(plan, true);
    plan.dropUnchanged();
    return writeSave(plan, "EditorNavmesh.save", result) && !plan.anyRefused();
}

} // namespace bf2editor
