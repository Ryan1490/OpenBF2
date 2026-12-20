// [CHOSEN, not recovered] docs/jobs.md.

#include "LineBatch.h"

#if !DEDICATED

#include "ObjectManager.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Jobs.h"
#include "../../Game/Objects/IObject.h"
#include "../../Physics/GeomUtil.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;      // Core/Globals.cpp
extern IBase*        objectManager;

namespace world {

IObject* getRootParent(const IObject* object);

namespace linebatch {
namespace {

// Below this many lines every one is computed where it is needed: waking the other threads would cost more.
const std::size_t kFewLines = 24;
const int kLinesPerPiece = 4;
const std::size_t kMostThreads = 16;

struct Line
{
    LineQuery query;
    LineStop  stop;
    int       next;                 // in its bucket
};

// The main thread's alone, but for `stop` while the lines are shared out. Entries past g_count are kept for the next pass.
std::vector<Line> g_lines;
std::size_t       g_count = 0;
std::vector<int>  g_buckets;        // a power of two of them
bool              g_open = false;   // between begin and end, when lines are shared out
bool              g_ran = false;    // and their answers are there

// Each thread's scratch on cache lines of its own.
struct ThreadScratch
{
    LineScratch lines;
    char        apart[128];
};
ThreadScratch g_scratch[kMostThreads];

enum Mode { kOff = 0, kOn = 1, kAlternate = 2 };

int fromEnvironment(const char* name, int otherwise)
{
    const char* const text = std::getenv(name);
    return text && *text ? std::atoi(text) : otherwise;
}

// BF2_LINE_JOBS: 0 computes every line where it is needed, 2 changes sides every two seconds (BF2_LINE_LOG tells the two apart).
Mode mode()
{
    static const int asked = fromEnvironment("BF2_LINE_JOBS", kOn);
    return asked == kOff ? kOff : asked == kAlternate ? kAlternate : kOn;
}

int checking()
{
    static const int asked = fromEnvironment("BF2_LINE_CHECK", 0);
    return asked;
}

typedef std::chrono::steady_clock Clock;

double milliseconds(Clock::time_point since)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - since).count();
}

// BF2_LINE_LOG: one line every two seconds (docs/jobs.md).
struct Log
{
    std::FILE*        file;
    bool              shared;       // the side these two seconds are on
    Clock::time_point start;
    Clock::time_point computing;    // when the last kLineUnknownTell was given
    unsigned          passes, asked, distinct, sharedOut, unsettled, stale, known, unknown;
    double            askMs, runMs, knownMs, unknownMs;
    unsigned          checked, different;      // since the start
};
Log g_log;

bool logging() { return g_log.file != 0; }

void clearCounts()
{
    g_log.passes = g_log.asked = g_log.distinct = g_log.sharedOut = g_log.unsettled = g_log.stale = 0;
    g_log.known = g_log.unknown = 0;
    g_log.askMs = g_log.runMs = g_log.knownMs = g_log.unknownMs = 0.0;
}

void writeLog()
{
    if (!logging() || g_log.passes == 0)
        return;
    const double passes = g_log.passes;
    std::fprintf(g_log.file,
                 "%s passes %u | per pass: asked %.1f distinct %.1f shared out %.1f unsettled %.1f stale %.1f known %.1f computed %.1f"
                 " | ms per pass: ask %.4f run %.4f known %.4f computed %.4f | checked %u different %u\n",
                 g_log.shared ? "shared" : "alone", g_log.passes, g_log.asked / passes, g_log.distinct / passes,
                 g_log.sharedOut / passes, g_log.unsettled / passes, g_log.stale / passes, g_log.known / passes,
                 g_log.unknown / passes, g_log.askMs / passes, g_log.runMs / passes, g_log.knownMs / passes,
                 g_log.unknownMs / passes, g_log.checked, g_log.different);
    std::fflush(g_log.file);
    clearCounts();
}

bool same(const LineQuery& a, const LineQuery& b)
{
    return std::memcmp(&a.from, &b.from, sizeof(Vec3)) == 0 && std::memcmp(&a.direction, &b.direction, sizeof(Vec3)) == 0
        && a.accepts == b.accepts && a.subject[0] == b.subject[0] && a.subject[1] == b.subject[1]
        && a.subject[2] == b.subject[2] && a.flags == b.flags && a.includeDynamic == b.includeDynamic
        && a.firstHit == b.firstHit;
}

std::size_t bucketOf(const LineQuery& query)
{
    std::uint32_t words[6];
    std::memcpy(words, &query.from, sizeof(Vec3));
    std::memcpy(words + 3, &query.direction, sizeof(Vec3));
    std::uint64_t mixed = reinterpret_cast<std::uintptr_t>(query.subject[0]) >> 4;
    for (int i = 0; i < 6; ++i)
        mixed = (mixed ^ words[i]) * 0x9E3779B97F4A7C15ull;
    return static_cast<std::size_t>(mixed >> 32) & (g_buckets.size() - 1);
}

int find(const LineQuery& query, std::size_t bucket)
{
    for (int i = g_buckets[bucket]; i != -1; i = g_lines[i].next)
        if (same(g_lines[i].query, query))
            return i;
    return -1;
}

void readLines(int begin, int end, int worker)
{
    const UncountedCollisionChecks uncounted;
    const ObjectManager* const manager = reinterpret_cast<const ObjectManager*>(objectManager);
    for (int i = begin; i < end; ++i)
        manager->readLine(g_lines[i].query, g_scratch[worker].lines, g_lines[i].stop);
}

// What the shipped query would have stored on its way, stored now that no other thread reads.
void store(const StaleRead& stale)
{
    if (stale.reads & StaleRead::kRoot)
        getRootParent(stale.object);
    if (stale.reads & StaleRead::kTransform)
        stale.object->getAbsoluteTransformation();
    if (stale.reads & StaleRead::kPosition)
        stale.object->getAbsolutePosition();
    if (stale.reads & StaleRead::kRadius)
        stale.object->getPhysicBoundingRadius();
    if (stale.reads & StaleRead::kInverse)
        stale.object->getInvAbsoluteTransformation();
}

bool hostBegin()
{
    const bool possible = jobs::threads() > 1 && mode() != kOff;
    if (logging())
    {
        if (milliseconds(g_log.start) >= 2000.0)
        {
            writeLog();
            g_log.start = Clock::now();
            g_log.shared = mode() == kAlternate ? !g_log.shared : true;
        }
        ++g_log.passes;
    }
    g_open = possible && (mode() != kAlternate || g_log.shared);
    g_ran = false;
    g_count = 0;
    if (g_open)
    {
        if (g_buckets.empty())
            g_buckets.resize(1024);
        std::memset(g_buckets.data(), 0xFF, g_buckets.size() * sizeof(int));
        g_log.computing = Clock::now();             // what follows, up to `run`, is the asking
    }
    return g_open;
}

void hostAsk(const LineQuery& query)
{
    if (!g_open)
        return;
    ++g_log.asked;
    const std::size_t bucket = bucketOf(query);
    if (find(query, bucket) != -1)
        return;
    if (g_count == g_lines.size())
        g_lines.resize(g_lines.empty() ? 256 : g_lines.size() * 2);
    Line& line = g_lines[g_count];
    line.query = query;
    line.stop.settled = false;
    line.next = g_buckets[bucket];
    g_buckets[bucket] = static_cast<int>(g_count++);
}

void hostRun()
{
    if (!g_open)
        return;
    g_log.distinct += static_cast<unsigned>(g_count);
    if (logging())
        g_log.askMs += milliseconds(g_log.computing);
    if (g_count < kFewLines)
        return;

    const Clock::time_point start = Clock::now();
    const int threads = jobs::threads();
    for (int i = 0; i < threads && i < static_cast<int>(kMostThreads); ++i)
        g_scratch[i].lines.stale.resize(0);
    jobs::share(static_cast<int>(g_count), kLinesPerPiece, &readLines);
    for (int i = 0; i < threads && i < static_cast<int>(kMostThreads); ++i)
    {
        const std::vector<StaleRead>& stale = g_scratch[i].lines.stale;
        for (std::size_t s = 0; s < stale.size(); ++s)
            store(stale[s]);
        g_log.stale += static_cast<unsigned>(stale.size());
    }
    g_ran = true;
    g_log.sharedOut += static_cast<unsigned>(g_count);
    if (logging())
    {
        g_log.runMs += milliseconds(start);
        for (std::size_t i = 0; i < g_count; ++i)
            g_log.unsettled += g_lines[i].stop.settled ? 0u : 1u;
    }
}

// BF2_LINE_CHECK: the answer is kept aside, the shipped query runs, and `tell` compares the two.
struct Expected
{
    bool     known;
    bool     hit;
    bool     written;               // the object was, even without a hit
    IObject* object;
    Vec3     point;
    Vec3     normal;
};
Expected g_expected;

LineAnswer unknown()
{
    g_expected.known = false;
    if (!logging() && checking() == 0)
        return kLineUnknown;
    ++g_log.unknown;
    g_log.computing = Clock::now();
    return kLineUnknownTell;
}

LineAnswer hostAnswer(const LineQuery& query, bool includeTerrain, bool terrainTwoSided, bool& hit, IObject*& hitObject,
                      Vec3& hitPoint, Vec3& hitNormal)
{
    if (!g_ran)
        return unknown();
    const Clock::time_point start = logging() ? Clock::now() : Clock::time_point();
    const int found = find(query, bucketOf(query));
    if (found == -1 || !g_lines[found].stop.settled)
        return unknown();

    const LineStop& stop = g_lines[found].stop;
    IObject* object = stop.object;
    Vec3 point = stop.point;
    Vec3 normal = stop.normal;
    const bool ground = includeTerrain
        && ObjectManager::terrainStopsLine(query.from, query.direction, terrainTwoSided, object, point, normal);
    const bool stopped = ground || object != 0;
    const bool written = stop.met || includeTerrain || terrainTwoSided;         // intersectLine's early way out
    ++g_log.known;
    if (checking())
    {
        g_expected.known = true;
        g_expected.hit = stopped;
        g_expected.written = written;
        g_expected.object = object;
        g_expected.point = point;
        g_expected.normal = normal;
        if (checking() == 2 && stopped)
            reinterpret_cast<unsigned char*>(&g_expected.point)[0] ^= 1u;
        return kLineUnknownTell;
    }
    hit = stopped;
    if (written)
        hitObject = object;
    if (stopped)
    {
        hitPoint = point;
        hitNormal = normal;
    }
    if (logging())
        g_log.knownMs += milliseconds(start);
    return kLineKnown;
}

void hostTell(const LineQuery&, bool hit, const IObject* hitObject, const Vec3& hitPoint, const Vec3& hitNormal)
{
    if (g_expected.known)
    {
        ++g_log.checked;
        if (hit != g_expected.hit || (g_expected.written && hitObject != g_expected.object)
            || (hit && (std::memcmp(&hitPoint, &g_expected.point, sizeof(Vec3)) != 0
                        || std::memcmp(&hitNormal, &g_expected.normal, sizeof(Vec3)) != 0)))
            ++g_log.different;
        return;
    }
    if (logging())
        g_log.unknownMs += milliseconds(g_log.computing);
}

void hostEnd()
{
    g_open = false;
    g_ran = false;
}

const LineBatch g_host = { &hostBegin, &hostAsk, &hostRun, &hostAnswer, &hostTell, &hostEnd };

} // anonymous namespace

void registerHost()
{
    const char* const path = std::getenv("BF2_LINE_LOG");
    if (path && *path)
        g_log.file = std::fopen(path, "a");
    if (logging())
    {
        std::fprintf(g_log.file, "run threads %d lines %d check %d\n", jobs::threads(), static_cast<int>(mode()), checking());
        std::fflush(g_log.file);
    }
    g_log.start = Clock::now();
    g_log.shared = true;
    clearCounts();
    classManager->registerSimpleSingleton(std::string(kLineBatchName), const_cast<LineBatch*>(&g_host));
}

void unregisterHost()
{
    hostEnd();
    if (logging())
    {
        writeLog();
        std::fclose(g_log.file);
        g_log.file = 0;
    }
    classManager->unregisterSimpleSingleton(std::string(kLineBatchName));
}

} // namespace linebatch
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
