// [CHOSEN, not recovered] See MapPictures.h and docs/maps.md. Client images only.

#include "../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32)

#include "MapPictures.h"
#include "Pages/PagesEngine.h"
#include "MapViews.h"
#include "MinimapFile.h"
#include "../Core/ClassManager.h"
#include "../Core/Ids.h"
#include "../Core/SettingsRepostitory.h"
#include "../Geom/XpLightManager.h"
#include "../IO/Console/Console.h"
#include "../IO/File/ZipPeek.h"
#include "../Math/Vec3.h"
#include "../Physics/HeightmapCluster.h"
#include "../RendMisc/IRenderView.h"
#if !defined(_MSC_VER)
#include "../RendMisc/NativePostProductionSlots.h"
#endif
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include "../Game/Objects/IObjectTemplate.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <future>
#include <iterator>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
extern ClassManager* classManager;
namespace world { extern IBase* heightmapCluster; }

namespace mappictures {
namespace {

const int kPictures = 4;
const int kWidest = 3440;
const int kLowest = 720;                    // a window lower than that makes no picture to keep
const int kFrames = 12;                     // of each view before its picture: patches, plants and lights catch up
const ULONGLONG kSettles = 300, kLongest = 15000;   // milliseconds, for one picture
const char* const kRecord = "openbf2-pictures.txt";
const char* const kMinimap = "ingameMap.dds";

// While the minimap is made: everything that stands there, as near as it can be, and nothing that moves or belongs to the hour.
struct Switch { const char* name; const char* value; };
const Switch kFromAbove[] = {
    { "renderer.minCullDistance",       "20000" },
    { "openbf2.image.detailDistance",   "4" },
    { "openbf2.image.detailFade",       "0" },      // or a square holds half of what was drawn from the place before
    { "openbf2.sunShadows.enabled",     "0" },      // those that lie still are in the light maps
    { "renderer.drawBundledMeshes",     "0" },      // vehicles, weapons, flags
    { "renderer.drawSkinnedMeshes",     "0" },
    { "renderer.drawParticles",         "0" },
    { "renderer.drawUndergrowth",       "0" },
    { "renderer.drawSkyDome",           "0" },
    { "renderer.drawPostProduction",    "0" },
    { "renderer.waterSpecularColor",    "0/0/0/0" },            // the sun would shine in each square once
    { "openbf2.image.everyTree",        "1" },
};
const int kSquareFrames = 8;
const ULONGLONG kSquareSettles = 150, kFirstSquareSettles = 1500;
const std::size_t kWorks = 4;                       // squares that are worked on at once, at most: 8 MB each
const float kAboveGround = 250.0f;                  // the camera, over the highest ground of a square

typedef unsigned long long Stamp;

struct Session
{
    bool        taking = false, aimed = false;
    std::string level, folder;              // where they go, with its last slash
    Stamp       stamp = 0;
    std::vector<int> numbers;               // of the pictures to take
    std::map<std::string, Stamp> own;       // the pictures of this game, by name, and what is in them
    std::vector<mapviews::View> views;
    std::size_t at = 0;
    int         frames = 0;
    ULONGLONG   began = 0, since = 0;
    std::string interfaceWas, tagsWere;         // the interface; names and flags that hang in the air
    bool        minimap = false;                // to be made, after the pictures
    std::shared_ptr<minimap::File> file;        // while it is made; also held by the works
    std::vector<std::future<bool> > works;      // the squares that were drawn and are put into it, on other threads
    minimap::Plan plan;
    int         square = 0, squares = 0;        // `squares` is told before the plan is made
    float       top = 0.0f, bottom = 0.0f;      // of what the camera has to see of this square
    std::vector<std::string> were;              // the values of kFromAbove before
    Vec4        air = {0.0f, 0.0f, 0.0f, 0.0f};     // the fog before, while `clear`
    bool        clear = false;
} s;

// The one that is drawn; the last one until the file is written.
minimap::Square squareNow() { return minimap::squareOf(s.plan, (std::min)(s.square, s.plan.count() - 1)); }

std::string s_refused;                      // the folder that could not be written to: not tried again in this run

Stamp mix(Stamp stamp, const void* data, std::size_t size)
{
    const unsigned char* const bytes = static_cast<const unsigned char*>(data);
    for (std::size_t i = 0; i < size; ++i)
        stamp = (stamp ^ bytes[i]) * 1099511628211ull;
    return stamp;
}

const Stamp kEmpty = 14695981039346656037ull;

std::string lower(std::string text)
{
    for (char& c : text)
        c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// What can be seen of the level: its archives without the layouts, the bots, the interface and the texts.
Stamp stampOf(const std::string& folder)
{
    std::vector<std::string> seen;
    for (const char* archive : { "/server.zip", "/client.zip" })
        for (const io::zippeek::Entry& one : io::zippeek::entries(folder + archive))
        {
            const std::string name = lower(one.name);
            bool other = name.empty() || name[name.size() - 1] == '/' || name.find(".desc") != std::string::npos;
            for (const char* part : { "gamemodes/", "ai/", "info/", "hud/", "editor/", "init" })
                other = other || name.compare(0, std::char_traits<char>::length(part), part) == 0;
            if (!other)
                seen.push_back(name + " " + std::to_string(one.check));
        }
    std::sort(seen.begin(), seen.end());    // an archive that was packed again is the same level
    Stamp stamp = kEmpty;
    for (const std::string& one : seen)
        stamp = mix(stamp, one.c_str(), one.size() + 1);
    return stamp;
}

bool whole(const std::string& path, std::string& data)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file)
        return false;
    data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return true;
}

bool there(const std::string& path) { return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::string nameOf(int number) { return "loadBackground" + std::to_string(number) + ".jpg"; }

void readRecord(Stamp& level)
{
    level = 0;
    s.own.clear();
    std::ifstream file((s.folder + kRecord).c_str());
    for (std::string line; std::getline(file, line);)
    {
        char name[64];
        Stamp value = 0;
        if (line.empty() || line[0] == '#' || std::sscanf(line.c_str(), "%63s %llx", name, &value) != 2)
            continue;
        if (std::string(name) == "level")
            level = value;
        else
            s.own[name] = value;
    }
}

void writeRecord()
{
    std::ofstream file((s.folder + kRecord).c_str());
    file << "# What OpenBF2 made itself for this level. A file that was changed or replaced by hand is never made again.\n" << std::hex
         << "level " << s.stamp << "\n";
    for (const auto& one : s.own)
        file << one.first << " " << one.second << "\n";
}

std::string console(const std::string& line)
{
    std::string answer;
    const int access = io::mainConsole->getAccess();
    io::mainConsole->setAccess(3);              // renderer.* asks for more than what a player may type
    io::mainConsole->executeLine(line + "\n", answer, false, false, false, false, false);
    io::mainConsole->setAccess(access);
    return answer;
}

// Everything of the level that stops a line; soldiers and vehicles are not asked for.
class Anything : public world::ObjectPredicator
{
public:
    virtual bool         predicate(world::IObject*) { return true; }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool         performCulling(world::IObject*) { return true; }
};

std::string digits(std::string text)
{
    text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return c < '0' || c > '9'; }), text.end());
    return text;
}

} // anonymous namespace

mapviews::Met sight(const mapviews::Point& from, const mapviews::Point& direction, float reach)
{
    mapviews::Met met = { mapviews::Sky, reach };
    const Vec3 start = { from.x, from.y, from.z }, way = { direction.x * reach, direction.y * reach, direction.z * reach };
    world::IObject* object = 0;
    Vec3 point = start, normal = { 0.0f, 0.0f, 0.0f };
    int part = 0;
    Anything anything;
    if (world::objectManager->intersectLine(object, point, normal, part, start, way, &anything, false, false, true, false, 0))
    {
        const float x = point.x - start.x, y = point.y - start.y, z = point.z - start.z;
        met.what = object ? mapviews::Object : mapviews::Ground;
        met.distance = std::sqrt(x * x + y * y + z * z);
    }
    if (direction.y < -0.0001f && world::heightmapCluster)
    {
        const float water = (static_cast<world::IHeightmapCluster*>(world::heightmapCluster)->getSeaWaterLevel() - start.y) / direction.y;
        if (water > 0.0f && water < met.distance)
        {
            met.what = mapviews::Water;
            met.distance = water;
        }
    }
    return met;
}

namespace {

std::string trimmed(const std::string& text)
{
    const char* const blank = " \t\r\n\"";
    const std::size_t first = text.find_first_not_of(blank);
    return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(blank) + 1 - first);
}

// The air of a level hides its ground from up here. The commander's view has the same need, and clears it like this
// (Player::setOverheadCameraTopDownView): the framework is a table of functions, 10 reads the fog and 9 sets it.
#if defined(_MSC_VER)
#define PICTURES_POST_CALL __thiscall
#else
#define PICTURES_POST_CALL
#endif
template<class Function> Function postSlot(void* post, unsigned int ordinal)
{
#if !defined(_MSC_VER)
    ordinal = dx9rend::native_post::slot(ordinal);
#endif
    return reinterpret_cast<Function>((*static_cast<void***>(post))[ordinal]);
}

void clearAir(bool clear)
{
    void* const post = clear == s.clear ? 0 : classManager->getSingleton(std::string("PostProductionFrameWork"));
    if (!post)
        return;
    Vec4 air = {0.0f, 1000000.0f, 0.0f, 1.0f};
    if (clear)
    {
        Vec4 now;
        s.air = *postSlot<Vec4* (PICTURES_POST_CALL*)(void*, Vec4*)>(post, 10)(post, &now);
    }
    else
        air = s.air;
    postSlot<void (PICTURES_POST_CALL*)(void*, const Vec4*)>(post, 9)(post, &air);
    s.clear = clear;
}
#undef PICTURES_POST_CALL

void asBefore()
{
    clearAir(false);
    for (std::size_t i = s.were.size(); i-- > 0;)
        if (!s.were[i].empty())
            console(std::string(kFromAbove[i].name) + " " + s.were[i]);
    s.were.clear();
}

// The ground and the water of the square that is drawn now.
void measureSquare()
{
    const minimap::Square square = squareNow();
    world::IHeightmapCluster* const ground = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    s.top = s.bottom = ground->getSeaWaterLevel();
    const int kSteps = 32;
    for (int row = 0; row <= kSteps; ++row)
        for (int column = 0; column <= kSteps; ++column)
        {
            const float x = square.x + square.edge * (static_cast<float>(column) / kSteps - 0.5f);
            const float z = square.z + square.edge * (static_cast<float>(row) / kSteps - 0.5f);
            const float y = static_cast<float>(ground->getWorldScaledHeightInWorldCoords(x, z));
            s.top = (std::max)(s.top, y);
            s.bottom = (std::min)(s.bottom, y);
        }
    s.top += kAboveGround;
    s.bottom -= 50.0f;
}

// How far is drawn: down to the lowest ground, and from the middle of the square to its corners, or what stands there is left out.
float depthOfSquare() { return s.top - s.bottom + squareNow().edge; }

// How large the ground, or the water, was drawn from up there, at one place out of eight points.
std::vector<float> sharesOfSquare(int& across)
{
    const minimap::Square square = squareNow();
    world::IHeightmapCluster* const ground = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    const float water = ground->getSeaWaterLevel(), away = dx9rend::projectionAway(depthOfSquare());
    const int steps = s.plan.tile / 8;
    across = steps + 1;
    std::vector<float> shares;
    shares.reserve(static_cast<std::size_t>(across) * across);
    for (int row = 0; row <= steps; ++row)
        for (int column = 0; column <= steps; ++column)
        {
            const float x = square.x + square.edge * (static_cast<float>(column) / steps - 0.5f);
            const float z = square.z - square.edge * (static_cast<float>(row) / steps - 0.5f);
            const float y = (std::max)(water, static_cast<float>(ground->getWorldScaledHeightInWorldCoords(x, z)));
            shares.push_back(away / (away + s.top - y));
        }
    return shares;
}

// False: nothing left to do.
bool beginMinimap(int height)
{
    if (!s.minimap || s.file)
        return false;
    const float world = static_cast<float>(settings->intGet(std::string("GLSWorldSizeX"), 0));
    s.plan = minimap::planFor(world, height);
    if (world <= 0.0f || !s.plan.tile || !world::heightmapCluster)
        return s.minimap = false;
    s.file.reset(new minimap::File(s.plan));
    for (const Switch& one : kFromAbove)
    {
        s.were.push_back(trimmed(console(one.name)));
        console(std::string(one.name) + " " + one.value);
    }
    clearAir(true);
    s.square = s.frames = 0;
    s.since = GetTickCount64();
    measureSquare();
    return true;
}

// A new file goes beside the old one first: a game that is stopped half way leaves no half of a picture.
bool keep(const std::string& name, const std::string& unfinished)
{
    if (MoveFileExA(unfinished.c_str(), (s.folder + name).c_str(), MOVEFILE_REPLACE_EXISTING))
        return true;
    DeleteFileA(unfinished.c_str());
    return false;
}

void finish(const char* why)
{
    asBefore();
    s.works.clear();                            // waits for them
    s.file.reset();
    console("renderer.drawHud " + (s.interfaceWas.empty() ? std::string("1") : s.interfaceWas));
    console("renderer.drawNametags " + (s.tagsWere.empty() ? std::string("1") : s.tagsWere));
    std::fprintf(stderr, "MapPictures: %s, %d of %d picture(s) in %.1f s%s%s, %s\n", s.level.c_str(), done(), total(),
                 (GetTickCount64() - s.began) / 1000.0, why[0] ? ", " : "", why, s.folder.c_str());
    s.taking = false;
    s.views.clear();
}

} // anonymous namespace

bool taking() { return s.taking; }
void clearFog(bool clear) { clearAir(clear); }
int  done() { return static_cast<int>(s.at); }
int  total() { return static_cast<int>(s.aimed ? s.views.size() : s.numbers.size()); }
float minimapPart() { return s.taking && s.file ? static_cast<float>(s.square) / s.plan.count() : -1.0f; }

// Milliseconds that are behind, and all of them. Nearly all of it is waiting for the level to come in, so that time tells
// more than the number of steps.
static double behind(double& whole)
{
    const double picture = kSettles + 150.0, square = kSquareSettles + 80.0, first = static_cast<double>(kFirstSquareSettles - kSquareSettles);
    const int squares = !s.minimap ? 0 : s.file ? s.plan.count() : s.squares ? s.squares : 16;
    whole = total() * picture + (squares ? squares * square + first : 0.0);
    const double here = static_cast<double>(GetTickCount64() - s.since);
    if (s.file)
        return total() * picture + (s.square ? first + s.square * square + (std::min)(here, square) : (std::min)(here, first + square));
    return done() * picture + (s.aimed && done() < total() ? (std::min)(here, picture) : 0.0);
}

float allParts()
{
    double whole = 0.0;
    const double past = behind(whole);
    return whole > 0.0 ? static_cast<float>((std::min)(1.0, past / whole)) : 0.0f;
}

double secondsLeft()
{
    double whole = 0.0;
    const double past = behind(whole);
    return (std::max)(0.0, whole - past) / 1000.0;
}

// OPENBF2_MAP_PICTURES: 0 for none at all, or a folder that gets them in place of the mod. For the tools that start the game.
std::string placeOf(const std::string& level, const std::string& folder)
{
    const char* const elsewhere = std::getenv("OPENBF2_MAP_PICTURES");
    return elsewhere && elsewhere[0] && std::strcmp(elsewhere, "0") != 0 ? std::string(elsewhere) + "/" + level + "/" : folder + "/Info/";
}

bool needed(const std::string& level, const std::string& folder)
{
    const bool pictures = wanted() && automatic() && pages::feature("autoPictures"), minimap = minimapAutomatic() && pages::feature("autoMinimap");
    if (s.taking || (!pictures && !minimap) || level.empty())
        return s.taking;
    const char* const elsewhere = std::getenv("OPENBF2_MAP_PICTURES");
    if (elsewhere && (!elsewhere[0] || std::strcmp(elsewhere, "0") == 0))
        return false;
    s = Session();
    s.level = level;
    s.folder = placeOf(level, folder);
    if (s.folder == s_refused)
        return false;
    s.stamp = stampOf(folder);
    Stamp before = 0;
    readRecord(before);
    // One that is there stays, unless it is this game's own and the level has changed. Only then the file is read: 43 MB for a
    // large minimap, at the beginning of every load.
    const auto missing = [before](const std::string& name) {
        if (!there(s.folder + name))
            return true;
        const std::map<std::string, Stamp>::const_iterator own = s.own.find(name);
        std::string data;
        return own != s.own.end() && before != s.stamp && whole(s.folder + name, data) && own->second == mix(kEmpty, data.data(), data.size());
    };
    for (int number = 1; pictures && number <= kPictures; ++number)     // the game itself writes no .png
        if (!there(s.folder + "loadBackground" + std::to_string(number) + ".png") && missing(nameOf(number)))
            s.numbers.push_back(number);
    s.minimap = minimap && missing(kMinimap);
    return !s.numbers.empty() || s.minimap;
}

bool begin(const std::string& level, const std::string& folder)
{
    if (s.taking || !io::mainConsole || !world::objectManager || !needed(level, folder))
        return s.taking;
    s.taking = true;
    s.began = s.since = GetTickCount64();
    s.interfaceWas = digits(console("renderer.drawHud"));
    s.tagsWere = digits(console("renderer.drawNametags"));
    console("renderer.drawHud 0");
    console("renderer.drawNametags 0");
    return true;
}

void aim(Mat4& camera)
{
    if (!s.taking)
        return;
    if (s.file)
    {
        const minimap::Square square = squareNow();
        const float down[16] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, square.x, s.top, square.z, 1.0f };
        std::copy(down, down + 16, camera.m);
        return;
    }
    if (!s.aimed && s.numbers.empty())
        s.aimed = true;
    if (!s.aimed)
    {
        s.aimed = true;
        s.since = GetTickCount64();
        std::vector<mapviews::Point> flags;
        const std::map<unsigned int, world::IObject*>& objects = world::objectManager->getAllRegisteredObjects();
        for (std::map<unsigned int, world::IObject*>::const_iterator it = objects.begin(); it != objects.end(); ++it)
            if (it->second && it->second->getTemplate() && it->second->getTemplate()->getClassID() == world::CID_ControlPointTemplate)
            {
                const Vec3& place = it->second->getAbsolutePosition();
                const mapviews::Point flag = { place.x, place.y, place.z };
                flags.push_back(flag);
            }
        // The one who made the level chose what is seen before the first spawn.
        mapviews::View first;
        first.at.x = camera.m[12];
        first.at.y = camera.m[13];
        first.at.z = camera.m[14];
        first.yaw = std::atan2(camera.m[8], camera.m[10]) * 57.29578f;
        first.pitch = std::asin((std::max)(-1.0f, (std::min)(1.0f, camera.m[9]))) * 57.29578f;
        mapviews::Point light = { 0.0f, -1.0f, 0.0f };
        if (geom::LightManager* const lights = geom::asLightManager(classManager->getSingleton(std::string("LightManager"))))
        {
            const Vec3 sun = lights->getSunDirection();
            light.x = sun.x;
            light.y = sun.y;
            light.z = sun.z;
        }
        s.views = mapviews::best(flags, std::vector<mapviews::View>(1, first), sight, light, static_cast<int>(s.numbers.size()));
        std::fprintf(stderr, "MapPictures: %s, %d flag(s), %d view(s) found in %d ms\n", s.level.c_str(), static_cast<int>(flags.size()),
                     static_cast<int>(s.views.size()), static_cast<int>(GetTickCount64() - s.since));
        s.since = GetTickCount64();
    }
    if (s.at >= s.views.size())
        return;
    const mapviews::View& view = s.views[s.at];
    const mapviews::Point ahead = mapviews::directionOf(view.yaw, view.pitch), right = mapviews::directionOf(view.yaw + 90.0f, 0.0f);
    float* const m = camera.m;
    m[0] = right.x; m[1] = right.y; m[2] = right.z; m[3] = 0.0f;
    m[4] = ahead.y * right.z - ahead.z * right.y;
    m[5] = ahead.z * right.x - ahead.x * right.z;
    m[6] = ahead.x * right.y - ahead.y * right.x;
    m[7] = 0.0f;
    m[8] = ahead.x; m[9] = ahead.y; m[10] = ahead.z; m[11] = 0.0f;
    m[12] = view.at.x; m[13] = view.at.y; m[14] = view.at.z; m[15] = 1.0f;
}

bool looksDown(float pixelsWide, float pixelsHigh, float& width, float& height, float& depth)
{
    if (!s.taking || !s.file)
        return false;
    const float metres = squareNow().edge / s.plan.tile;       // a pixel
    width = pixelsWide * metres;
    height = pixelsHigh * metres;
    depth = depthOfSquare();
    return true;
}

// No more than `most` squares are being worked on: waits for that, or says no.
static bool workedOn(std::size_t most, bool waits, bool& good)
{
    while (s.works.size() > most)
    {
        if (!waits && s.works.front().wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        good = s.works.front().get() && good;
        s.works.erase(s.works.begin());
    }
    return true;
}

// The square that was drawn. Straightening and compressing it takes a tenth of a second: aside, the loading page goes on.
static void takeSquare(bool (*read)(int side, unsigned* points))
{
    const int side = s.plan.tile, number = s.square;
    std::vector<unsigned> points(static_cast<std::size_t>(side) * side);
    bool good = read(side, &points[0]);
    if (!good || !workedOn(kWorks - 1, true, good) || !good)
        return finish("the minimap could not be read");
    int across = 0;
    std::vector<float> shares = sharesOfSquare(across);
    const std::shared_ptr<minimap::File> file = s.file;
    s.works.push_back(std::async(std::launch::async, [file, number, side, across](const std::vector<unsigned>& seen, const std::vector<float>& parts) {
        try
        {
            file->put(number, minimap::straightened(seen, side, parts, across));
            return true;
        }
        catch (const std::exception&)           // no memory left
        {
            return false;
        }
    }, std::move(points), std::move(shares)));
    s.frames = 0;
    s.since = GetTickCount64();
    if (++s.square < s.plan.count())
        measureSquare();
}

// The file, once every square is in it.
static void writeMinimap()
{
    bool good = true;
    if (!workedOn(0, false, good))
        return;
    if (!good)
        return finish("no memory left for the minimap");
    const std::vector<unsigned char>& bytes = s.file->finish();
    std::fprintf(stderr, "MapPictures: %s, minimap of %d points for %d m, %d squares, %.2f %% of it without any colour\n", s.level.c_str(),
                 s.plan.side, static_cast<int>(s.plan.world), s.plan.count(), 100.0 * s.file->blackShare());
    if (!there(s.folder))
        CreateDirectoryA(s.folder.substr(0, s.folder.size() - 1).c_str(), 0);
    const std::string unfinished = s.folder + kMinimap + ".part";
    std::ofstream out(unfinished.c_str(), std::ios::binary);
    out.write(reinterpret_cast<const char*>(&bytes[0]), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out || !keep(kMinimap, unfinished))
    {
        DeleteFileA(unfinished.c_str());
        s_refused = s.folder;
        return finish("this folder cannot be written to");
    }
    s.own[kMinimap] = mix(kEmpty, &bytes[0], bytes.size());
    writeRecord();
    finish("with its minimap");
}

void take(bool (*save)(const char* file, int widest), bool (*read)(int side, unsigned* points), int height)
{
    if (!s.taking)
        return;
    const ULONGLONG now = GetTickCount64();
    if (now - s.since > kLongest)
        return finish("no longer waited for");
    if (!s.aimed)
        return;
    if (!save || !read || height < kLowest)
        return finish("the window is too small");
    if (s.minimap && !s.squares)
        s.squares = minimap::planFor(static_cast<float>(settings->intGet(std::string("GLSWorldSizeX"), 0)), height).count();
    if (s.file)
    {
        if (s.square >= s.plan.count())
            writeMinimap();
        else if (++s.frames >= kSquareFrames && now - s.since >= (s.square ? kSquareSettles : kFirstSquareSettles))
            takeSquare(read);
        return;
    }
    if (s.at >= s.views.size())
    {
        if (!beginMinimap(height))
            finish(s.numbers.empty() ? "" : "no good view");
        return;
    }
    if (++s.frames < kFrames || now - s.since < kSettles)
        return;
    const std::string name = nameOf(s.numbers[s.at]), unfinished = s.folder + name + ".part";
    std::string data;
    if (!there(s.folder))
        CreateDirectoryA(s.folder.substr(0, s.folder.size() - 1).c_str(), 0);
    if (!save(unfinished.c_str(), kWidest) || !whole(unfinished, data) || data.empty()
        || !keep(name, unfinished))
    {
        DeleteFileA(unfinished.c_str());
        s_refused = s.folder;
        return finish("this folder cannot be written to");
    }
    s.own[name] = mix(kEmpty, data.data(), data.size());
    writeRecord();
    ++s.at;
    s.frames = 0;
    s.since = GetTickCount64();
    if (s.at >= s.views.size() && !beginMinimap(height))
        finish("");
}

} // namespace mappictures
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
