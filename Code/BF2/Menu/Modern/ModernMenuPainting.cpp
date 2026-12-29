// [CHOSEN, not recovered] See ModernMenuPainting.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuPainting.h"
#include "ModernMenuWeaponArt.h"

#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Game/Kits/Accessories.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Kits/WeaponVariants.h"
#include "../../Game/Objects/Base/SimpleObjectTemplate.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/ArchiveReadAhead.h"
#include "../../IO/File/FileManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <map>
#include <memory>
#include <sstream>

namespace dice {
namespace hfe {
namespace modern {
namespace painting {

namespace {

const int kWide = 512, kHigh = 192;             // of a picture; those of the mods are about as large
const int kMost = 1024;                         // dots of a texture that are looked at

std::string lower(std::string text)
{
    for (char& one : text)
        one = one == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(one)));
    return text;
}

std::string leafOf(const std::string& path) { return path.substr(path.find_last_of("/\\") + 1); }

double now() { return g_system ? g_system->getWallClockTime() : 0.0; }

// What the workers have; the game does not touch it while they are at it.
struct Work
{
    std::string                         meshFile;
    modernmenu::ArtMesh                 mesh;
    std::vector<std::string>            names;  // of the textures, each once
    std::vector<int>                    whose;  // of each piece, in `names`
    std::vector<std::string>            files;  // likewise as `names`
    std::string                         like;   // the picture of the mod
    std::string                         picture;
};

struct Job
{
    enum Step { Asked, ReadsMesh, Parses, ReadsTextures, Draws, Done, Failed };
    Step        step = Asked;
    int         number = 0;
    double      at = 0.0;
    std::string title, folder, mesh;            // for the log; of its scripts, with the slash
    std::vector<std::pair<std::string, std::string>> colours;   // by the name of the file: that one instead
    std::string suffix;                         // of the colours of the level, where it has none of these: "woodland"
    std::string like;                           // the file of the picture that the mod has of it
    std::shared_ptr<Work> work;
    std::future<void>     busy;
};

std::map<std::string, Job> s_jobs;              // by weapon and what is on it
int                        s_numbers = 0;
const io::ArchiveReadAhead* s_reads = 0;        // the batch of ours that is being read; a level that is loaded meanwhile puts its own in the place of it

std::string fileOf(const std::string& path)
{
    std::string data;
    io::IStream* const file = io::fileManager && io::fileManager->fileExists(path) ? io::fileManager->open(path, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return data;
    const int size = file->getAvailableBytes();
    if (size > 0 && size < (64 << 20))
    {
        data.resize(static_cast<std::size_t>(size));
        data.resize(file->read(&data[0], static_cast<unsigned int>(size)));
    }
    file->release();
    return data;
}

io::IFileReadAhead* ahead()
{
    return io::fileManager ? static_cast<io::IFileReadAhead*>(io::fileManager->queryInterface(io::IID_IFileReadAhead)) : 0;
}

void begins(const std::vector<std::string>& paths)
{
    io::IFileReadAhead* const reader = ahead();
    std::vector<const char*> names;
    for (const std::string& path : paths)
        if (!path.empty())
            names.push_back(path.c_str());
    s_reads = 0;
    if (!reader || names.empty())
        return;
    reader->beginReadAhead(&names[0], static_cast<unsigned int>(names.size()));
    s_reads = io::ArchiveReadAhead::current();
}

void ends()
{
    if (s_reads && s_reads == io::ArchiveReadAhead::current() && ahead())
        ahead()->endReadAhead();
    s_reads = 0;
}

// Which file a piece has its colours from: the one that he has put there, or its own. The mesh may name one that lies beside it.
std::string textureOf(const Job& job, const std::string& name)
{
    if (name.empty())
        return std::string();
    const std::string leaf = lower(leafOf(name));
    for (const auto& one : job.colours)
        if (lower(one.first) == leaf && io::fileManager->fileExists(one.second))
            return one.second;
    const std::string beside = job.folder + "Textures/" + leafOf(name);
    if (!job.suffix.empty())                    // as TextureManager looks for them
        for (const std::string& one : { name, beside })
        {
            const std::string of = one.substr(0, one.rfind('.')) + "_" + job.suffix + ".dds";
            if (io::fileManager->fileExists(of))
                return of;
        }
    return io::fileManager->fileExists(name) ? name : io::fileManager->fileExists(beside) ? beside : std::string();
}

bool isDone(std::future<void>& busy) { return busy.valid() && busy.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

void fails(Job& job, const char* why)
{
    std::fprintf(stderr, "Painting: %s: %s\n", job.title.c_str(), why);
    job.step = Job::Failed;
    job.work.reset();
}

// One step of one of them. True: it has done something, and that is enough for this picture.
bool step(Job& job)
{
    switch (job.step)
    {
    case Job::Asked:
        if (io::ArchiveReadAhead::current())    // a level is being loaded
            return true;
        job.work = std::make_shared<Work>();
        begins({ job.folder + "Meshes/" + job.mesh });
        job.step = Job::ReadsMesh;
        job.at = now();
        return true;
    case Job::ReadsMesh:
    {
        if (now() - job.at < 0.15 && now() >= job.at)
            return true;
        job.work->meshFile = fileOf(job.folder + "Meshes/" + job.mesh);
        job.work->like = job.like.empty() ? std::string() : fileOf(job.like);
        ends();
        const std::shared_ptr<Work> work = job.work;
        job.busy = std::async(std::launch::async, [work] {
            if (!modernmenu::readMesh(work->meshFile, work->mesh))
                work->mesh.pieces.clear();
            work->meshFile = std::string();
        });
        job.step = Job::Parses;
        return true;
    }
    case Job::Parses:
        if (!isDone(job.busy))
            return true;
        job.busy.get();
        if (job.work->mesh.pieces.empty())
        {
            fails(job, "its mesh cannot be read");
            return true;
        }
        for (const modernmenu::ArtMesh::Piece& piece : job.work->mesh.pieces)
        {
            const std::string name = textureOf(job, piece.texture);
            std::vector<std::string>& names = job.work->names;
            const std::size_t there = std::find(names.begin(), names.end(), name) - names.begin();
            if (there == names.size())
                names.push_back(name);
            job.work->whose.push_back(static_cast<int>(there));
        }
        begins(job.work->names);
        job.step = Job::ReadsTextures;
        job.at = now();
        return true;
    case Job::ReadsTextures:
    {
        if (now() - job.at < 0.3 && now() >= job.at)
            return true;
        if (job.work->files.size() < job.work->names.size())        // one with each picture: they are large
        {
            const std::string& name = job.work->names[job.work->files.size()];
            job.work->files.push_back(name.empty() ? std::string() : fileOf(name));
            return true;
        }
        ends();
        const std::shared_ptr<Work> work = job.work;
        job.busy = std::async(std::launch::async, [work] {
            std::vector<modernmenu::ArtPaint> paints(work->files.size());
            for (std::size_t i = 0; i < paints.size(); ++i)
            {
                modernmenu::readPaint(work->files[i], kMost, paints[i]);
                work->files[i] = std::string();
            }
            std::vector<const modernmenu::ArtPaint*> of;
            for (const int one : work->whose)
                of.push_back(paints[one].dots.empty() ? 0 : &paints[one]);
            modernmenu::ArtPaint like;
            const bool left = !modernmenu::readPicture(work->like, like) || !modernmenu::looksRight(work->mesh, like);
            work->picture = modernmenu::drawSide(work->mesh, of, kWide, kHigh, left);
            work->like = std::string();
            work->mesh = modernmenu::ArtMesh();
        });
        job.step = Job::Draws;
        return true;
    }
    case Job::Draws:
        if (!isDone(job.busy))
            return true;
        job.busy.get();
        if (job.work->picture.empty())
        {
            fails(job, "there is nothing to draw");
            return true;
        }
        job.step = Job::Done;
        if (std::getenv("OPENBF2_MENU_TRACE"))
            std::fprintf(stderr, "Painting: %s is drawn, %d textures\n", job.title.c_str(), static_cast<int>(job.work->names.size()));
        return true;
    default:
        return false;
    }
}

// The colours of this level, as its scripts have set them. Asked for once in a while: it goes by the console.
std::string suffixNow()
{
    static std::string s_suffix;
    static double s_asked = -10.0;
    if (io::mainConsole && (now() - s_asked > 3.0 || now() < s_asked))
    {
        s_asked = now();
        std::string answer;
        const int access = io::mainConsole->getAccess();
        io::mainConsole->setAccess(3);
        io::mainConsole->executeLine("texturemanager.customTextureSuffix\n", answer, false, false, false, false, false);
        io::mainConsole->setAccess(access);
        const std::size_t from = answer.find_first_not_of(" \t\r\n\""), to = answer.find_last_not_of(" \t\r\n\"");
        s_suffix = from == std::string::npos ? std::string() : answer.substr(from, to - from + 1);
        if (s_suffix.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
            s_suffix.clear();                   // it says something else
    }
    return s_suffix;
}

} // anonymous namespace

std::string picture(const std::string& weapon, const std::string& seen, const std::vector<std::string>& accessories, bool own, const std::string& like)
{
    if (weapon.empty() || (accessories.empty() && !own) || !world::objectTemplateManager)
        return std::string();
    const std::string suffix = own ? suffixNow() : std::string();
    std::string key = seen + (own ? "@" + suffix : std::string());
    for (const std::string& one : accessories)
        key += "+" + one;
    const auto known = s_jobs.find(key);
    if (known != s_jobs.end())
        return known->second.step == Job::Done ? "game:@paint/" + std::to_string(known->second.number) + ".tga" : std::string();

    if (!kits::templateOf(seen))                // not in this level
        return std::string();
    Job job;
    job.number = ++s_numbers;
    job.title = key;
    job.like = like.compare(0, 5, "game:") == 0 ? like.substr(5) : like;
    job.step = Job::Failed;                     // nothing on it has other colours: that stays so
    std::istringstream lines(kits::paintText(kits::rack(), weapon, accessories, "-"));
    std::string command, name, from, to;
    while (lines >> command >> name >> from >> to)
        job.colours.push_back(std::make_pair(from, to));
    job.suffix = job.colours.empty() ? suffix : std::string();     // what other colours have no file for is as the weapon was made: BundledMeshStateManager
    const world::IObjectTemplate* const made = job.colours.empty() && !own ? 0 : kits::templateOf(seen);
    // What is held in a hand does not answer to IID_ISimpleObjectTemplate (GenericFireArmTemplate.cpp), but it is one.
    world::SimpleObjectTemplate* const simple = made ? static_cast<world::SimpleObjectTemplate*>(const_cast<world::IObjectTemplate*>(made)->queryImplementation(world::CID_SimpleObjectTemplate)) : 0;
    if (made && (!simple || simple->getGeometry().empty()))
        std::fprintf(stderr, "Painting: %s: it has no mesh\n", key.c_str());
    else if (made)
    {
        const std::string file = world::objectTemplateManager->getWorkingFolderAndFile(made->getName());
        job.folder = file.substr(0, file.find_last_of("/\\") + 1);
        job.mesh = simple->getGeometry() + ".bundledmesh";
        if (io::fileManager && io::fileManager->fileExists(job.folder + "Meshes/" + job.mesh))
            job.step = Job::Asked;
        else
            std::fprintf(stderr, "Painting: %s: there is no %sMeshes/%s\n", key.c_str(), job.folder.c_str(), job.mesh.c_str());
    }
    s_jobs.insert(std::make_pair(key, std::move(job)));
    return std::string();
}

bool read(const std::string& name, std::string& data)
{
    const int number = std::atoi(name.c_str());
    for (const auto& one : s_jobs)
        if (one.second.number == number && one.second.step == Job::Done)
        {
            data = one.second.work->picture;
            return !data.empty();
        }
    return false;
}

void frame()
{
    for (auto& one : s_jobs)                    // one after the other: there is one batch of files at a time
        if (step(one.second))
            return;
}

} // namespace painting
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
