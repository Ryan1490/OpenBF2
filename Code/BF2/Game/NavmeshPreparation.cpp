// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshPreparation.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>
#include <map>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#if defined(__linux__)
#include <sys/prctl.h>
#endif
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

#include "../AI/AIDLL/AI/Navmesh/NavmeshOwn.h"
#include "../AI/AIInterface/BFKnowledge/BFNavmeshWorld.h"
#include "../Core/ClassManager.h"
#include "../Core/Debug.h"
#include "../Core/SettingsRepostitory.h"
#include "../Core/StringUtil.h"
#include "../IO/File/ArchivePut.h"
#include "../IO/File/FileManager.h"
#include "GameServer/ServerSettings.h"
#include "GraphicsSettingsEngine.h"
#include "IModInfo.h"
#include "MapList.h"
#include "../External/zlib-1.2.3/zlib.h"

namespace dice {
namespace hfe {

extern ClassManager* classManager;
void atIncLoadCallback();                               // Game/Main/BF2Engine.cpp

namespace navmesh {

namespace {

typedef std::chrono::steady_clock Clock;

const char* const kProgress = "preparation.txt";        // of all of them, what the menu and the editor look at
const char* const kLevel = "preparation_level.txt";     // of the one that is being made
const char* const kCoop = "gpm_coop";
#if DEDICATED
const char* const kLog = "NavmeshPreparation.log";      // not that of the game, which may be played meanwhile
const double kSilence = 900.0;                          // seconds without a sign of life: a large level loads for minutes
const int kFrames = 400;                                // of a level that has loaded, and seconds, until its AI must have spoken
const double kSeconds = 60.0;
#endif

double secondsSince(const Clock::time_point& from) { return std::chrono::duration<double>(Clock::now() - from).count(); }

std::string modPath()
{
    std::string mod = settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2"));
    mod.erase(mod.find_last_not_of("/\\") + 1);
    return mod;
}

// Beside the meshes the game keeps.
std::string pathOf(const char* name)
{
    const std::string mod = modPath();
    return "@HOME@/mods/" + mod.substr(mod.find_last_of("/\\") + 1) + "/cache/navmesh/" + name;
}

std::string onDisk(const std::string& name)
{
    std::string path;
    io::fileManager->getWritePath(name, path);
    return path;
}

std::string textOf(const std::string& path, io::IFileSystem* files)
{
    io::FileInfo info;
    unsigned int read = 0;
    if (!files->getFileInfo(path, info) || !info.size || info.size > 1u << 22)
        return std::string();
    std::string text(info.size, '\0');
    return files->readFile(path, &text[0], info.size, read) ? text.substr(0, read) : std::string();
}

std::string readText(const char* name) { return textOf(onDisk(pathOf(name)), io::fileManager->getBaseSystem()); }

void writeText(const char* name, const std::string& text)
{
    io::fileManager->writeFile(pathOf(name), text.data(), static_cast<unsigned int>(text.size()), true);
}

struct Child
{
    bool is, named;
    std::string name;
    int size, percent, frames;

    Clock::time_point since;                    // the first of these frames

    Child() : is(false), named(false), size(0), percent(-1), frames(0) {}
};

Child& child()
{
    static Child one;
    return one;
}

void tell(const LevelProgress& level, bool over)
{
    Progress all;
    all.levels.push_back(level);
    all.over = over;
    writeText(kLevel, all.text());
}

// The loaded process has threads, a network and a Python: nothing of that has to be put away.
void leave(const LevelProgress& level)
{
    tell(level, true);
    std::fflush(0);
    std::_Exit(level.state == LevelProgress::Failed ? 1 : 0);
}

const IModInfo::Mod* currentMod()
{
    IModInfo* const mods = static_cast<IModInfo*>(classManager->getSingleton(std::string("ModInfo")));
    return mods ? mods->getCurrentMod() : 0;
}

// Of another format it is none: nothing reads it any more. `loose`: a place on the disk, whatever is mounted.
bool isMesh(const std::string& name, bool loose)
{
    io::IFileSystem* const files = loose ? io::fileManager->getBaseSystem() : io::fileManager;
    io::IStream* const stream = files->fileExists(name) ? files->open(name, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!stream)
        return false;
    unsigned int head[2] = {0, 0};
    const bool whole = stream->read(head, sizeof(head)) == sizeof(head);
    stream->release();
    return whole && ai::isOwnOfToday(head);
}

std::string folderOf(const std::string& level) { return modPath() + "/Levels/" + level; }

const char* const kMeshFile = "/AIPathFinding/Navmesh.bin";
const char* const kOldFile = "/AI/Navmesh.bin";         // where it lay before 29/12/2026

// The mesh of a level that lies beside its archives; empty: there is none.
std::string looseMesh(const std::string& level)
{
    const std::string file = onDisk("@ROOT@/" + folderOf(level) + kMeshFile), old = onDisk("@ROOT@/" + folderOf(level) + kOldFile);
    return isMesh(file, true) ? file : isMesh(old, true) ? old : std::string();
}

bool readBytes(const std::string& name, std::vector<unsigned char>& out)
{
    std::FILE* const file = std::fopen(name.c_str(), "rb");
    out.clear();
    if (!file)
        return false;
    std::vector<unsigned char> piece(1 << 20);
    std::size_t got = 0;
    while ((got = std::fread(&piece[0], 1, piece.size(), file)) > 0)
        out.insert(out.end(), piece.begin(), piece.begin() + got);
    const bool good = !std::ferror(file);
    std::fclose(file);
    return good && !out.empty();
}

bool isOnDisk(const std::string& name) { return io::fileManager->getBaseSystem()->fileExists(onDisk("@ROOT@/" + name)); }

// `looks`: into their archives as well.
std::vector<LevelFound> levelsOf(const IModInfo::Mod& mod, bool looks)
{
    std::vector<LevelFound> found;
    for (std::size_t i = 0; i < mod.maps.size(); ++i)
    {
        const IModInfo::Map& map = mod.maps[i];
        LevelFound one;
        one.name = map.path;
        for (std::size_t j = 0; j < map.gameModes.size(); ++j)
            for (std::size_t k = 0; k < map.gameModes[j].mapTypes.size() && !compareIgnoreCase(map.gameModes[j].name, kCoop); ++k)
                one.size = (std::max)(one.size, map.gameModes[j].mapTypes[k].players);
        // The list also has the levels of the mod it borrows from, under the same names or others. One that is still being built may
        // have no .desc yet.
        const std::string level = folderOf(map.path);
        const bool loose = !looseMesh(map.path).empty();
        one.isMods = isOnDisk(level + "/Info/" + map.path + ".desc") || isOnDisk(level + "/server.zip");
        bool known = false;
        for (std::size_t j = 0; j < found.size() && !known; ++j)
            known = !compareIgnoreCase(found[j].name, one.name);
        if (known)
            continue;
        one.hasMesh = loose;
        one.packs = loose && isOnDisk(level + "/server.zip");
        if (looks && one.isMods && one.size)
        {
            io::fileManager->permitMountArchives(true);
            io::fileManager->mountArchive(level + "/server.zip", level, true);
            io::fileManager->permitMountArchives(false);
            one.hasAi = io::fileManager->fileExists(level + "/AI/AI.ai");
            if (!loose)
                one.hasMesh = isMesh(level + kMeshFile, false) || isMesh(level + kOldFile, false);
            io::fileManager->unmountArchive(level + "/server.zip");
        }
        found.push_back(one);
    }
    return found;
}

LevelProgress failed(const std::string& why)
{
    LevelProgress level;
    level.name = child().name;
    level.state = LevelProgress::Failed;
    level.note = why;
    return level;
}

// ---- processes

#if defined(_WIN32)
typedef HANDLE Process;
const Process kNone = 0;
#else
typedef pid_t Process;
const Process kNone = 0;
#endif

#if defined(_WIN32)
// One of them at a time, whoever starts it: they would write the same report.
const char* const kWork = "Local\\OpenBF2NavmeshPreparation";
const char* const kStop = "Local\\OpenBF2NavmeshPreparationStop";

bool isAnyAtWork()
{
    const HANDLE work = OpenMutexA(SYNCHRONIZE, FALSE, kWork);
    if (work)
        CloseHandle(work);
    return work != 0;
}

// `together`: goes when this process goes, however that happens.
Process launch(const std::string& exe, const std::string& options, bool together)
{
    static HANDLE job = 0;
    if (together && !job)
    {
        job = CreateJobObjectA(0, 0);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    }
    SECURITY_ATTRIBUTES inherits = {sizeof(inherits), 0, TRUE};
    const HANDLE nowhere = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherits, OPEN_EXISTING, 0, 0);
    // That handle and no other: it may outlive the game, and must not hold on to its sockets and files.
    HANDLE only = nowhere;
    SIZE_T room = 0;
    InitializeProcThreadAttributeList(0, 1, 0, &room);
    std::vector<char> list(room ? room : 1);
    STARTUPINFOEXA how = {};
    how.StartupInfo.cb = sizeof(how);
    how.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    how.StartupInfo.hStdInput = how.StartupInfo.hStdOutput = how.StartupInfo.hStdError = nowhere;
    how.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(&list[0]);
    if (!InitializeProcThreadAttributeList(how.lpAttributeList, 1, 0, &room)
        || !UpdateProcThreadAttribute(how.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &only, sizeof(only), 0, 0))
    {
        CloseHandle(nowhere);
        return kNone;
    }
    PROCESS_INFORMATION made = {};
    std::string line = "\"" + exe + "\" " + options;
    line += '\0';
    const DWORD mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);        // handed down: nobody is there to press OK
    const BOOL good = CreateProcessA(exe.c_str(), &line[0], 0, 0, TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED
                                     | BELOW_NORMAL_PRIORITY_CLASS, 0, 0, &how.StartupInfo, &made);
    SetErrorMode(mode);
    DeleteProcThreadAttributeList(how.lpAttributeList);
    CloseHandle(nowhere);
    if (!good)
        return kNone;
    if (together)
        AssignProcessToJobObject(job, made.hProcess);
    ResumeThread(made.hThread);
    CloseHandle(made.hThread);
    return made.hProcess;
}

// Whether it has ended within that time.
bool ends(Process process, int milliseconds, int& code)
{
    DWORD left = 0;
    if (WaitForSingleObject(process, milliseconds) == WAIT_TIMEOUT)
        return false;
    GetExitCodeProcess(process, &left);
    CloseHandle(process);
    code = static_cast<int>(left);
    return true;
}

void end(Process process) { TerminateProcess(process, 2); }

std::string ownFile()
{
    char file[MAX_PATH];
    const DWORD length = GetModuleFileNameA(0, file, MAX_PATH);
    return length && length < MAX_PATH ? std::string(file, length) : std::string();
}
#elif DEDICATED
std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    bool quoted = false, open = false;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == '"')
        {
            quoted = !quoted;
            continue;
        }
        const bool gap = !quoted && line[i] == ' ';
        if (!gap && !open)
            words.push_back(std::string());
        open = !gap;
        if (!gap)
            words.back() += line[i];
    }
    return words;
}

Process launch(const std::string& exe, const std::string& options, bool)
{
    std::vector<std::string> words = wordsOf(options);
    words.insert(words.begin(), exe);
    std::vector<char*> list;
    for (std::size_t i = 0; i < words.size(); ++i)
        list.push_back(&words[i][0]);
    list.push_back(0);
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
    Process made = kNone;
    const int wrong = posix_spawn(&made, exe.c_str(), &files, 0, &list[0], environ);
    posix_spawn_file_actions_destroy(&files);
    return wrong ? kNone : made;
}

bool ends(Process process, int milliseconds, int& code)
{
    int status = 0;
    if (waitpid(process, &status, WNOHANG) == 0)
    {
        usleep(milliseconds * 1000);
        return false;
    }
    code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    return true;
}

void end(Process process) { kill(process, SIGKILL); }

std::string ownFile()
{
    char file[4096];
    const ssize_t length = readlink("/proc/self/exe", file, sizeof(file));
    return length > 0 ? std::string(file, length) : std::string();
}
#endif

} // namespace

// No match makes a mesh: the editor and +prepareNavmeshes do (docs/navmesh.md). A level without one is played with that of the original game.
// Our own benches play levels whose mesh they make as they go: OPENBF2_MAKE_NAVMESH=1 in the environment, which no player and no mod can set from a file.
bool isChosen()
{
    static const char* const s_tool = std::getenv("OPENBF2_MAKE_NAVMESH");
    return s_tool && s_tool[0] == '1';
}

bool isUsed()
{
    const char* const kFile = "AI/AIDefault.ai";
    const std::string loose = textOf(onDisk("@ROOT@/" + modPath() + "/" + kFile), io::fileManager->getBaseSystem());
    return selectsMeshes(loose.empty() ? textOf(kFile, io::fileManager) : loose);
}

bool isChild() { return child().is; }
bool isNamed() { return child().named; }

void progress(int done, int count)
{
    const int percent = count > 0 ? static_cast<int>(100.0 * done / count) : child().percent;       // 0 of 0: it is over
    if (!child().is || percent == child().percent)
        return;
    child().percent = percent;
    LevelProgress level;
    level.name = child().name;
    level.state = LevelProgress::Making;
    level.percent = percent;
    tell(level, false);
}

void finish(const ai::NavmeshPrepared& result)
{
    if (!child().is)
        return;
    LevelProgress level;
    level.name = child().name;
    level.state = result.state == ai::NavmeshPrepared::Written ? LevelProgress::Written
                : result.state == ai::NavmeshPrepared::Kept ? LevelProgress::Kept : LevelProgress::Failed;
    level.percent = 100;
    level.seconds = result.seconds;
    level.bytes = result.bytes;
    level.flags = result.flags;
    level.vehicles = result.vehicles;
    level.note = result.note;
    leave(level);
}

#if DEDICATED

namespace {

bool g_asked = false;
std::string g_levels;

// Where whoever started it reads: its window, if it has one, and the log its processes write to as well.
void report(const std::string& line)
{
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
    if (std::FILE* const log = std::fopen(kLog, "a"))
    {
        std::fprintf(log, "%s\n", line.c_str());
        std::fclose(log);
    }
}

// ---- into the archive of the level

bool writeBytes(const std::string& name, const std::vector<unsigned char>& bytes)
{
    std::FILE* const file = std::fopen(name.c_str(), "wb");
    if (!file)
        return false;
    const bool good = std::fwrite(&bytes[0], 1, bytes.size(), file) == bytes.size();
    return std::fclose(file) == 0 && good;
}

bool deflates(const std::vector<unsigned char>& from, std::vector<unsigned char>& to)
{
    z_stream stream = {};
    if (deflateInit2(&stream, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return false;
    to.resize(from.size() + from.size() / 1000 + 1024);
    stream.next_in = const_cast<Bytef*>(&from[0]);
    stream.avail_in = static_cast<uInt>(from.size());
    stream.next_out = &to[0];
    stream.avail_out = static_cast<uInt>(to.size());
    const bool good = deflate(&stream, Z_FINISH) == Z_STREAM_END;
    to.resize(stream.total_out);
    deflateEnd(&stream);
    return good;
}

bool isTheSame(const std::vector<unsigned char>& packed, const std::vector<unsigned char>& bytes)
{
    std::vector<unsigned char> back(bytes.size() + 1);
    z_stream stream = {};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
        return false;
    stream.next_in = const_cast<Bytef*>(&packed[0]);
    stream.avail_in = static_cast<uInt>(packed.size());
    stream.next_out = &back[0];
    stream.avail_out = static_cast<uInt>(back.size());
    const bool good = inflate(&stream, Z_FINISH) == Z_STREAM_END && stream.total_out == bytes.size();
    inflateEnd(&stream);
    return good && std::equal(bytes.begin(), bytes.end(), back.begin());
}

// The mesh that lies beside the archives goes into that of the server, with the meshes of the original game. The archive is written anew beside the old one, read
// back and compared, and takes its place only then: whatever goes wrong, the level has the archive it had, and its mesh beside it. `note`: how large, or why not.
bool packs(const std::string& level, std::string& note)
{
    using namespace io::archiveput;
    const std::string folder = onDisk("@ROOT@/" + folderOf(level)), archive = folder + "/server.zip", fresh = archive + ".new", old = archive + ".old", loose = looseMesh(level);
    Bytes zip, mesh, written, back;
    atIncLoadCallback();                                // the watchdog ends a server that is silent for half a minute
    if (loose.empty() || !readBytes(archive, zip) || !readBytes(loose, mesh))
    {
        note = "it lies beside the archives: " + archive + " cannot be read";
        return false;
    }
    File file;
    file.name = kMeshFile + 1;
    file.method = Z_DEFLATED;
    file.size = static_cast<unsigned int>(mesh.size());
    file.crc = static_cast<unsigned int>(crc32(crc32(0, 0, 0), &mesh[0], static_cast<uInt>(mesh.size())));
    const std::time_t now = std::time(0);
    const std::tm when = *std::localtime(&now);
    file.time = static_cast<unsigned short>(when.tm_hour << 11 | when.tm_min << 5 | when.tm_sec / 2);
    file.date = static_cast<unsigned short>((when.tm_year - 80) << 9 | (when.tm_mon + 1) << 5 | when.tm_mday);
    std::string why;
    const bool packed = deflates(mesh, file.packed) && isTheSame(file.packed, mesh);
    atIncLoadCallback();
    if (!packed)
        why = "it cannot be packed";
    else if (put(zip, file, written, why) && (!writeBytes(fresh, written) || !readBytes(fresh, back) || back != written))
        why = "it cannot be written (no room left, or no right to)";
    else if (why.empty())
        keeps(zip, back, file.name, why);
    atIncLoadCallback();
    if (why.empty())
    {
        std::remove(old.c_str());
        if (std::rename(archive.c_str(), old.c_str()) != 0)
            why = "the archive is in use: is a game, a server or an editor open on this level?";
        else if (std::rename(fresh.c_str(), archive.c_str()) != 0)
        {
            std::rename(old.c_str(), archive.c_str());
            why = "it cannot take the place of the archive";
        }
    }
    if (!why.empty())
    {
        std::remove(fresh.c_str());
        note = "it lies beside the archives, not in server.zip: " + why;
        return false;
    }
    std::remove(old.c_str());
    std::remove(loose.c_str());
    char text[96];
    std::sprintf(text, "in server.zip, %.1f MB there", file.packed.size() / 1048576.0);
    note = text;
    return true;
}

// For the processes to come; without a value it is taken away.
void setVariable(const char* name, const char* value)
{
#if defined(_WIN32)
    _putenv_s(name, value);
#else
    *value ? setenv(name, value, 1) : unsetenv(name);
#endif
}

// What the engine cannot go on from. Its own way is a window with a button.
void cannotGoOn(DebugType, const std::string&, const std::string&, int, const std::string&, const std::string& text, const std::string&, void*)
{
    leave(failed("the level does not load: " + text));
}

#if defined(_WIN32)
HANDLE g_stop = 0;
bool isToStop() { return g_stop && WaitForSingleObject(g_stop, 0) == WAIT_OBJECT_0; }
#else
bool isToStop() { return false; }
#endif

// The one that is being made, from its own process until that ends. False when somebody has stopped all of it.
bool make(const std::string& exe, const std::string& commandLine, const LevelFound& level, bool named, Progress& all, std::size_t rank)
{
    LevelProgress& mine = all.levels[rank];
    const std::string name = mine.name;
    writeText(kLevel, "\n");
    char which[64];
    std::sprintf(which, ":%d:%d\"", level.size, named ? 1 : 0);
    const Process process = launch(exe, commandLine + " +navmeshLevel \"" + level.name + which, true);
    if (process == kNone)
    {
        mine.state = LevelProgress::Failed;
        mine.note = "the server could not be started once more";
        return true;
    }
    Clock::time_point heard = Clock::now();
    std::string last;
    int code = 0;
    bool silent = false;
    while (!ends(process, 300, code))
    {
        atIncLoadCallback();                            // the watchdog ends a server that is silent for half a minute
        if (isToStop())
        {
            end(process);
            while (!ends(process, 300, code))
                atIncLoadCallback();
            return false;
        }
        const std::string text = readText(kLevel);
        Progress one;
        if (text != last && one.read(text) && one.levels.size() == 1)
        {
            last = text;
            heard = Clock::now();
            if (one.levels[0].state == LevelProgress::Making)
            {
                mine.percent = one.levels[0].percent;
                writeText(kProgress, all.text());
            }
        }
        if (!silent && secondsSince(heard) > kSilence)
        {
            silent = true;
            end(process);
        }
    }
    Progress one;
    if (one.read(readText(kLevel)) && one.over && one.levels.size() == 1)
    {
        mine = one.levels[0];
        mine.name = name;
        return true;
    }
    char text[160];
    if (silent)
        std::sprintf(text, "nothing came from it for %.0f minutes: stopped", kSilence / 60.0);
    else
        std::sprintf(text, "the server stopped on it (code %d, 0x%08X)", code, static_cast<unsigned int>(code));
    mine.state = LevelProgress::Failed;
    mine.note = text;
    return true;
}

} // namespace

void ask(const std::string& levels)
{
    g_asked = true;
    g_levels = levels;
}

void become(const std::string& level)
{
    const std::size_t last = level.rfind(':'), first = last == std::string::npos || !last ? std::string::npos : level.rfind(':', last - 1);
    if (first == std::string::npos)
        return;
    child().is = true;
    child().name = level.substr(0, first);
    child().size = std::atoi(level.substr(first + 1).c_str());
    child().named = level.substr(last + 1) == "1";
#if defined(__linux__)
    prctl(PR_SET_PDEATHSIG, SIGKILL);                               // not without the server that wants it; Windows has a job for that
#endif
}

void leaveSettings()
{
    if (!child().is)
        return;
    serverSettings->m_configFile.clear();
    mapList->m_configFile.clear();
}

bool isAsked() { return g_asked && !child().is; }

int run(const std::string& commandLine)
{
    const IModInfo::Mod* const mod = currentMod();
    const std::string exe = ownFile();
    if (!mod || exe.empty())
    {
        std::printf("There is no mod %s here: start it from the folder of the game, with +modPath mods/<mod>.\n", modPath().c_str());
        return 1;
    }
#if defined(_WIN32)
    const HANDLE work = CreateMutexA(0, FALSE, kWork);              // goes with this process
    if (!work || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        std::printf("Meshes are being made already, from the menu, the editor or another window: wait for that to end.\n");
        return 1;
    }
    g_stop = CreateEventA(0, TRUE, FALSE, kStop);
#else
    const int levels = open(onDisk("@ROOT@/" + modPath() + "/Levels").c_str(), O_RDONLY | O_CLOEXEC);
    if (levels >= 0 && flock(levels, LOCK_EX | LOCK_NB))            // goes with this process
    {
        std::printf("Meshes of this mod are being made already: wait for that to end.\n");
        return 1;
    }
#endif
    const std::vector<LevelFound> found = levelsOf(*mod, true);
    std::vector<LevelOrder> orders;
    Progress all;
    choose(g_levels, found, orders, all.levels);
    for (std::size_t i = 0; i < all.levels.size(); ++i)
    {
        // One that lies beside the archives, made before they took it in, goes there now: nothing has to be made for that.
        for (std::size_t j = 0; j < found.size(); ++j)
            if (all.levels[i].state == LevelProgress::Kept && found[j].packs && !compareIgnoreCase(found[j].name, all.levels[i].name))
                packs(found[j].name, all.levels[i].note);
        std::printf("%s\n", describe(all.levels[i]).c_str());
        std::fflush(stdout);
    }
    const std::size_t rest = all.levels.size();
    for (std::size_t i = 0; i < orders.size(); ++i)
    {
        LevelProgress one;
        one.name = found[orders[i].rank].name;
        all.levels.push_back(one);
    }
    std::printf("%s: %u levels to make a navigation mesh for\n", modPath().c_str(), static_cast<unsigned int>(orders.size()));
    // One log for all of them, begun anew here: each process adds to it.
    if (std::FILE* const log = orders.empty() ? 0 : std::fopen(kLog, "w"))
        std::fclose(log);
    setVariable("OPENBF2_NAVMESH_LOG", kLog);
    // And none of the others, those a player has asked for included: they are of a game (Core/GameLogs.h).
    setVariable("OPENBF2_NO_GAME_LOGS", "1");
    const char* const asked[] = {"BF2_FRAME_LOG", "BF2_SPLIT_LOG", "BF2_SPLIT_CHECK", "BF2_FIRE_LOG", "BF2_SOUND_LOG"};
    for (std::size_t i = 0; i < sizeof(asked) / sizeof(asked[0]); ++i)
        setVariable(asked[i], "");
    const Clock::time_point start = Clock::now();
    bool goesOn = true;
    for (std::size_t i = 0; goesOn && i < orders.size(); ++i)
    {
        LevelProgress& one = all.levels[rest + i];
        one.state = LevelProgress::Making;
        writeText(kProgress, all.text());
        report("[" + std::to_string(i + 1) + "/" + std::to_string(orders.size()) + "] " + one.name + "...");
        goesOn = make(exe, commandLine, found[orders[i].rank], orders[i].named, all, rest + i);
        if (!goesOn)
            all.giveUp();
        if (one.state == LevelProgress::Written && isOnDisk(folderOf(one.name) + "/server.zip"))
        {
            std::string where;
            // What was said of one beside the archive and one in it is over: there is the new one alone.
            if (packs(one.name, where) && one.note.compare(0, 21, "the level has another") == 0)
                one.note.clear();
            one.note += (one.note.empty() ? "" : "; ") + where;
        }
        report("  " + describe(one));
        for (std::size_t j = 0; j < one.flags.size(); ++j)
            report("    " + one.flags[j]);
        for (std::size_t j = 0; j < one.vehicles.size(); ++j)
            report("    " + one.vehicles[j]);
    }
    all.over = true;
    writeText(kProgress, all.text());
    if (!goesOn)
        std::printf("Stopped.\n");
    const int bad = all.count(LevelProgress::Failed);
    std::printf("Done in %.0f s: %d written, %d had one, %d left out, %d failed.%s%s%s\n", secondsSince(start),
                all.count(LevelProgress::Written), all.count(LevelProgress::Kept), all.count(LevelProgress::Skipped), bad,
                orders.empty() ? "" : " Details in ", orders.empty() ? "" : kLog, orders.empty() ? "" : ".");
    std::fflush(stdout);
    return bad || !goesOn ? 1 : 0;
}

void takeOver()
{
    if (!child().is)
        return;
    setDebugCallback(DebugTypeAssert, cannotGoOn, 0);
    setDebugCallback(DebugTypeError, cannotGoOn, 0);
    MapList::Entry entry;
    entry.name = child().name;
    entry.gameMode = kCoop;
    entry.mapSize = static_cast<unsigned short>(child().size);
    mapList->m_entries.assign(1, entry);
    mapList->m_currentMap = 0;
    mapList->internalSetDirty();
    settings->stringSet(std::string("GSLoadLevel"), std::string());
    // Its own machine alone: no firewall asks, no list shows it, and no other server is in its way.
#if defined(_WIN32)
    const int port = 20000 + static_cast<int>(GetCurrentProcessId() / 4 % 9000);
#else
    const int port = 20000 + static_cast<int>(getpid() % 9000);
#endif
    settings->intSet(std::string("GSPort"), port);
    serverSettings->m_serverIP = "127.0.0.1";
    serverSettings->m_interfaceIP = "127.0.0.2";                    // GameSpy takes 127.0.0.1 for every address there is
    serverSettings->m_serverPort = port;
    serverSettings->m_gameSpyPort = port + 10000;
    serverSettings->m_internet = serverSettings->m_punkBuster = serverSettings->m_voipEnabled = serverSettings->m_autoRecord = false;
    serverSettings->m_ranked = false;
    serverSettings->m_adminScript.clear();
    serverSettings->m_maxPlayers = (std::max)(serverSettings->m_maxPlayers, child().size);
}

void frame()
{
    if (!child().is)
        return;
    if (!child().frames++)
        child().since = Clock::now();
    if (child().frames > kFrames && secondsSince(child().since) > kSeconds)
        leave(failed("the level has loaded, but its bots have not"));
}

#endif // DEDICATED

// ---- from the menu and the editor

namespace {

Process g_process = kNone;

#if defined(_WIN32)
// An older server knows nothing of that option: it would open for players instead.
bool knowsHow(const std::string& server)
{
    static std::map<std::string, std::pair<unsigned long long, bool> > known;
    WIN32_FILE_ATTRIBUTE_DATA its;
    if (!GetFileAttributesExA(server.c_str(), GetFileExInfoStandard, &its) || (its.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return false;
    const unsigned long long since = static_cast<unsigned long long>(its.ftLastWriteTime.dwHighDateTime) << 32 | its.ftLastWriteTime.dwLowDateTime;
    std::pair<unsigned long long, bool>& one = known[server];
    if (one.first == since)
        return one.second;
    one = std::make_pair(since, false);
    if (std::FILE* const file = std::fopen(server.c_str(), "rb"))
    {
        std::string bytes(its.nFileSizeLow, '\0');
        bytes.resize(bytes.empty() ? 0 : std::fread(&bytes[0], 1, bytes.size(), file));
        std::fclose(file);
        one.second = bytes.find("prepareNavmeshes") != std::string::npos;
    }
    return one.second;
}
#endif

// Beside this program, or beside its folder: the packages of the client and of the server may be kept apart.
std::string serverFile()
{
#if defined(_WIN32)
    const std::string own = ownFile(), folder = own.substr(0, own.find_last_of("\\/") + 1);
#if defined(_WIN64)
    const char* const name = "bf2_w64ded.exe";
#else
    const char* const name = "bf2_w32ded.exe";
#endif
    const std::string places[] = {folder + name, folder + "server\\" + name, folder + "x64\\" + name, folder + "..\\x64\\" + name,
                                  folder + "..\\server\\" + name, folder + "..\\bin_w64ded\\" + name};
    for (std::size_t i = 0; i < sizeof(places) / sizeof(places[0]); ++i)
        if (knowsHow(places[i]))
            return places[i];
#endif
    return std::string();
}

} // namespace

bool canStart(std::string& why)
{
#if defined(_WIN32)
    if (!serverFile().empty())
        return true;
    why = "the dedicated server of this version (bf2_w64ded.exe) is not beside this program";
#else
    why = "start the dedicated server yourself, with +prepareNavmeshes all";
#endif
    return false;
}

bool start(const std::string& levels, std::string& why)
{
#if defined(_WIN32)
    if (isRunning())
    {
        why = "it is at work already";
        return false;
    }
    if (!canStart(why))
        return false;
    if (levels.find_first_of("\"+") != std::string::npos)
    {
        why = "the name of that level cannot be handed on";
        return false;
    }
    writeText(kProgress, Progress().text());
    g_process = launch(serverFile(), "+modPath \"" + modPath() + "\" +noStatusMonitor 1 +prepareNavmeshes \"" + levels + "\"", false);
    if (g_process == kNone)
        why = "the server could not be started";
    return g_process != kNone;
#else
    (void)levels;
    canStart(why);
    return false;
#endif
}

bool isRunning()
{
#if defined(_WIN32)
    int code = 0;
    if (g_process != kNone && ends(g_process, 0, code))
        g_process = kNone;
    return g_process != kNone || isAnyAtWork();
#else
    return false;
#endif
}

void stop()
{
#if defined(_WIN32)
    if (!isRunning())
        return;
    const HANDLE bell = OpenEventA(EVENT_MODIFY_STATE, FALSE, kStop);
    if (bell)
    {
        SetEvent(bell);
        CloseHandle(bell);
    }
    else if (g_process != kNone)
        end(g_process);                                             // still starting: it has made nothing yet
#endif
}

bool look(Progress& progress)
{
    Progress next;
    if (!next.read(readText(kProgress)))
        return false;
    const bool runs = isRunning();
    if (!runs && !next.over)
        next.read(readText(kProgress));                             // it may have ended between the two
    if (!runs && !next.over)                                        // whoever was at it is gone, and did not say how it ended
        next.giveUp();
    progress = next;
    return true;
}

std::vector<LevelFound> levels()
{
    const IModInfo::Mod* const mod = currentMod();
    std::vector<LevelFound> found = mod ? levelsOf(*mod, false) : std::vector<LevelFound>();
    for (std::size_t i = found.size(); i-- > 0;)
        if (!found[i].isMods || !found[i].size)
            found.erase(found.begin() + i);
    return found;
}

bool hasMesh(const std::string& level)
{
    if (!looseMesh(level).empty())
        return true;
    // In its archive: the list of that is short, and nothing of it has to be mounted.
    io::archiveput::Bytes zip;
    std::vector<io::archiveput::Entry> entries;
    std::size_t directory = 0, end = 0;
    std::string why;
    if (!readBytes(onDisk("@ROOT@/" + folderOf(level) + "/server.zip"), zip) || !io::archiveput::list(zip, entries, directory, end, why))
        return false;
    for (std::size_t i = 0; i < entries.size(); ++i)
        if (io::archiveput::isSame(entries[i].name, kMeshFile + 1) || io::archiveput::isSame(entries[i].name, kOldFile + 1))
            return true;
    return false;
}

} // namespace navmesh
} // namespace hfe
} // namespace dice
