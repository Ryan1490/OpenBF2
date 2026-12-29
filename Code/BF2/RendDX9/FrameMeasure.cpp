// [CHOSEN, not recovered] Per-frame render measurements. See FrameMeasure.h and docs/render-measure.md.

#ifdef BF2_IMAGE_RENDDX9

#include "FrameMeasure.h"

#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/Frontier.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "RendDX9Base.h"
#include "../IO/Console/Console.h"

#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <intrin.h>

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_rendererBase;                                              // RendDX9Init.cpp
int readIntSetting(const char* name, int defaultValue);                   // RendDX9Init.cpp
void rendererRequestScreenDump(void* renderer, const std::string& name);  // RendDX9Draw.cpp

namespace measure {

bool g_enabled = false;
bool g_steps   = false;

namespace {

const char* const kStepNames[StepCount] = { "shadows", "depth", "ground", "objects", "grass", "terrain", "sky", "effects", "picture",
                                            "weapon", "interface", "finish" };

typedef std::chrono::steady_clock Clock;

struct Row
{
    int          tick;                      // world tick the frame was drawn at
    float        frame;                     // from this renderFrame call to the next, ms
    float        render;                    // inside renderFrame, waits included, ms
    float        wait[WaitKindCount];       // ms
    float        gpu;                       // graphics card time, ms; negative when unknown
    float        slack;                     // time the card still had to spend on the filler, ms
    double       thread;                    // processor cycles this thread itself ran, from this renderFrame call to the next
    unsigned int draws;
    unsigned int triangles;
    bool         presented;
};

struct Capture
{
    int         tick;
    std::string name;                       // of the picture; for a command, the line itself
};

// One frame's timestamp queries. `filled` fires when the card has finished the filler.
struct Slot
{
    IDirect3DQuery9* disjoint;
    IDirect3DQuery9* frequency;
    IDirect3DQuery9* begin;
    IDirect3DQuery9* end;
    IDirect3DQuery9* filled;
    IDirect3DQuery9* step[StepCount];       // "steps 1" only: the start of each stage but the first
    unsigned int     stepsBegun;            // one bit for each stage that this frame had
    int              row;                   // the frame they measured, or -1
};

// "steps 1" only: the time of each stage of a frame, ms. 0 when the frame did not have it.
struct Steps
{
    float processor[StepCount];
    float gpu[StepCount];
};

const unsigned int kSlotCount  = 8;         // above the five frames the fence ring can queue
const unsigned int kFillerSize = 4096;

// The d3d9.h values. The native hosts' subset header does not name them; their devices refuse the queries.
const D3DQUERYTYPE kTimestamp          = static_cast<D3DQUERYTYPE>(10);
const D3DQUERYTYPE kTimestampDisjoint  = static_cast<D3DQUERYTYPE>(11);
const D3DQUERYTYPE kTimestampFrequency = static_cast<D3DQUERYTYPE>(12);
const DWORD        kIssueBegin         = 2;

// settings file
std::string          s_output;
std::vector<Capture> s_captures;            // in tick order
std::vector<Capture> s_commands;            // in tick order
int                  s_presentEvery = 1;
int                  s_isolateGpu   = 0;
bool                 s_stepsTaken   = false;                     // g_steps as the settings file asked for it: finish() clears that one first
int                  s_lastTick     = INT_MAX;
float                s_seconds      = 0.0f;                      // 0: no end by time

std::vector<Row>  s_rows;
std::vector<Steps> s_stepRows;              // beside s_rows, "steps 1" only
Step              s_step = StepShadows;     // the stage under way
Clock::time_point s_stepStart;
Clock::time_point s_frameStart;
unsigned long long s_threadCycles = 0;      // of this thread, at the start of the frame
unsigned long long s_firstCounter = 0;      // the processor's own counter and the time, when the first frame started
unsigned long long s_lastCounter = 0;       // when the last one did
Clock::time_point  s_firstTime;
Clock::time_point s_waitStart;
std::size_t       s_nextCapture = 0, s_nextCommand = 0;
unsigned int      s_otherDraws = 0, s_otherTriangles = 0;   // countDraw, since the renderer started
unsigned int      s_drawsBefore = 0, s_trianglesBefore = 0;

Slot               s_slots[kSlotCount];
bool               s_queriesReady = false, s_queriesRefused = false;
bool               s_slotOpen = false;      // the current frame's queries are started and not yet ended
IDirect3DSurface9* s_filler[2] = { 0, 0 };
unsigned int       s_fillerCopies = 16;

float milliseconds(Clock::duration duration)
{
    return std::chrono::duration<float, std::milli>(duration).count();
}

IDirect3DDevice9* device()
{
    return static_cast<RendDX9Base*>(g_rendererBase)->device;
}

// Draws and primitives issued since the renderer started. The statistics block keeps a running total
// (+0x34) and the current scene's row (+0x17C), which each scene start adds to the total.
void countersNow(unsigned int& draws, unsigned int& triangles)
{
    const unsigned char* const stats = static_cast<RendDX9Base*>(g_rendererBase)->renderStats;
    const unsigned int* const  total   = reinterpret_cast<const unsigned int*>(stats + 0x34);
    const unsigned int* const  current = reinterpret_cast<const unsigned int*>(stats + 0x17C);
    const unsigned int kPrimitives = 17, kIndexed = 18, kPlain = 20, kUserPointer = 22;
    draws = s_otherDraws + total[kIndexed] + current[kIndexed] + total[kPlain] + current[kPlain]
          + total[kUserPointer] + current[kUserPointer];
    triangles = s_otherTriangles + total[kPrimitives] + current[kPrimitives];
}

// Waits for a query result, giving up after a fifth of a second.
bool readQuery(IDirect3DQuery9* query, void* data, unsigned int size)
{
    const Clock::time_point limit = Clock::now() + std::chrono::milliseconds(200);
    HRESULT result;
    while ((result = query->GetData(data, size, D3DGETDATA_FLUSH)) == S_FALSE)
        if (Clock::now() > limit)
            return false;
    return result == S_OK;
}

void collect(Slot& slot)
{
    if (slot.row < 0)
        return;
    BOOL               disjoint = TRUE;
    unsigned long long frequency = 0, begin = 0, end = 0;
    if (readQuery(slot.disjoint, &disjoint, sizeof(disjoint))
        && readQuery(slot.frequency, &frequency, sizeof(frequency))
        && readQuery(slot.begin, &begin, sizeof(begin)) && readQuery(slot.end, &end, sizeof(end))
        && !disjoint && frequency && end >= begin)
    {
        s_rows[slot.row].gpu = static_cast<float>(static_cast<double>(end - begin) * 1000.0 / frequency);
        unsigned long long from = begin, next = 0;
        unsigned int       stage = StepShadows;
        for (unsigned int i = StepShadows + 1; s_stepsTaken && i <= StepCount; ++i)
        {
            if (i == StepCount)
                next = end;
            else if (!(slot.stepsBegun & 1u << i) || !readQuery(slot.step[i], &next, sizeof(next)))
                continue;
            s_stepRows[slot.row].gpu[stage] = next > from ? static_cast<float>(static_cast<double>(next - from) * 1000.0 / frequency) : 0.0f;
            from  = next;
            stage = i;
        }
    }
    slot.row = -1;
}

template <class T> void releaseAndClear(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

// Default-pool surfaces must be gone before the device is reset.
void releaseDeviceObjects()
{
    for (unsigned int i = 0; i < kSlotCount; ++i)
    {
        Slot& slot = s_slots[i];
        releaseAndClear(slot.disjoint);
        releaseAndClear(slot.frequency);
        releaseAndClear(slot.begin);
        releaseAndClear(slot.end);
        releaseAndClear(slot.filled);
        for (unsigned int k = 0; k < StepCount; ++k)
            releaseAndClear(slot.step[k]);
        slot.row = -1;
    }
    releaseAndClear(s_filler[0]);
    releaseAndClear(s_filler[1]);
    s_queriesReady = false;
    s_slotOpen     = false;
}

class DeviceListener : public DeviceLostResetListener
{
public:
    void onDeviceLost() override { releaseDeviceObjects(); }
    void onDeviceReset() override {}
    void onDeviceDestroy() override { releaseDeviceObjects(); }
};

DeviceListener s_deviceListener;

bool createDeviceObjects()
{
    bool ok = true;
    for (unsigned int i = 0; i < kSlotCount; ++i)
    {
        Slot& slot = s_slots[i];
        ok = ok && device()->CreateQuery(kTimestampDisjoint, &slot.disjoint) == D3D_OK
                && device()->CreateQuery(kTimestampFrequency, &slot.frequency) == D3D_OK
                && device()->CreateQuery(kTimestamp, &slot.begin) == D3D_OK
                && device()->CreateQuery(kTimestamp, &slot.end) == D3D_OK
                && device()->CreateQuery(D3DQUERYTYPE_EVENT, &slot.filled) == D3D_OK;
        for (unsigned int k = StepShadows + 1; ok && g_steps && k < StepCount; ++k)
            ok = device()->CreateQuery(kTimestamp, &slot.step[k]) == D3D_OK;
        slot.row = -1;
    }
    for (unsigned int i = 0; ok && s_isolateGpu && i < 2; ++i)
        ok = device()->CreateRenderTarget(kFillerSize, kFillerSize, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0,
                                          FALSE, &s_filler[i], 0) == D3D_OK;
    if (!ok)
    {
        releaseDeviceObjects();
        ::renddx9abi::logf("BF2_MEASURE: no timestamp queries on this device, the gpu column stays empty");
    }
    return ok;
}

// The processor and the card work at the same time, so the card may starve between two batches and the
// interval between two timestamps then measures the processor. With "gpu 1" the card first gets copies
// that last longer than the processor needs to issue the frame: it then draws the frame in one go.
void fillGpu(Slot& slot)
{
    const RECT inside = { 1, 1, static_cast<LONG>(kFillerSize) - 1, static_cast<LONG>(kFillerSize) - 1 };
    for (unsigned int i = 0; i < s_fillerCopies; ++i)
        device()->StretchRect(s_filler[i & 1], &inside, s_filler[~i & 1], 0, D3DTEXF_LINEAR);
    slot.filled->Issue(D3DISSUE_END);
}

// Measures how long the filler outlasts the processor's work and keeps that margin near two milliseconds.
float waitFiller(Slot& slot)
{
    const Clock::time_point start = Clock::now();
    if (!readQuery(slot.filled, 0, 0))
        return 0.0f;
    const float slack = milliseconds(Clock::now() - start);
    if (slack < 1.5f && s_fillerCopies < 1024)
        s_fillerCopies += 1 + s_fillerCopies / 8;
    else if (slack > 3.0f && s_fillerCopies > 8)
        s_fillerCopies -= 1 + s_fillerCopies / 16;
    return slack;
}

Slot& currentSlot() { return s_slots[s_rows.size() % kSlotCount]; }

void readSetting(const std::string& line)
{
    std::istringstream values(line);
    std::string        key;
    if (!(values >> key) || key[0] == '#')
        return;
    bool    ok    = true;
    int     count = 1;
    Capture capture;
    if (key == "output")
    {
        std::getline(values >> std::ws, s_output);
        s_output.erase(s_output.find_last_not_of(" \t\r") + 1);
    }
    else if (key == "present")
    {
        ok             = values >> count && count > 0;
        s_presentEvery = ok ? count : 1;
    }
    else if (key == "gpu")
        ok = static_cast<bool>(values >> s_isolateGpu);
    else if (key == "steps")
    {
        ok      = static_cast<bool>(values >> count);
        g_steps = ok && count != 0;
    }
    else if (key == "stop")
        ok = static_cast<bool>(values >> s_lastTick);
    else if (key == "seconds")
        ok = static_cast<bool>(values >> s_seconds);
    else if (key == "capture")
    {
        ok = static_cast<bool>(values >> capture.tick >> capture.name);
        if (ok)
            s_captures.push_back(capture);
    }
    else if (key == "command")
    {
        ok = static_cast<bool>(values >> capture.tick) && std::getline(values >> std::ws, capture.name);
        if (ok)
            s_commands.push_back(capture);
    }
    else
        ok = false;
    if (!ok)
        ::renddx9abi::logf("BF2_MEASURE: setting not understood: %s", line.c_str());
}

} // namespace

void start()
{
    const char* const path = std::getenv("BF2_MEASURE");
    if (!path || !*path)
        return;
    std::ifstream file(path);
    std::string   line;
    while (std::getline(file, line))
        readSetting(line);
    g_enabled = !s_output.empty();
    g_steps = s_stepsTaken = g_steps && g_enabled;
    ::renddx9abi::logf("BF2_MEASURE: %s, output \"%s\", one frame in %d presented, gpu %d, %u captures",
                       g_enabled ? "on" : "off", s_output.c_str(), s_presentEvery, s_isolateGpu,
                       static_cast<unsigned int>(s_captures.size()));
    if (!g_enabled)
        return;
    s_rows.reserve(1 << 16);
    std::atexit([] { finish(); });          // the game was closed before `seconds` or `stop`: what there is so far
    registerDeviceLostResetListener(&s_deviceListener, 3);
}

void finish()
{
    if (!g_enabled)
        return;
    g_enabled = g_steps = false;
    for (unsigned int i = 0; s_queriesReady && i < kSlotCount; ++i)
        collect(s_slots[i]);
    unregisterDeviceLostResetListener(&s_deviceListener);
    releaseDeviceObjects();

    std::FILE* const file = std::fopen(s_output.c_str(), "wb");
    if (!file)
    {
        ::renddx9abi::logf("BF2_MEASURE: cannot write \"%s\"", s_output.c_str());
        return;
    }
    // A thread's cycles are counted with the steady counter of the processor.
    const double perCycle = s_rows.size() > 1
        ? milliseconds(s_frameStart - s_firstTime) / (static_cast<double>(s_lastCounter - s_firstCounter) + 1.0) : 0.0;
    std::fprintf(file, "tick;frame_ms;render_ms;present_ms;fence_ms;gpu_ms;slack_ms;draws;triangles;presented;thread_ms");
    for (unsigned int k = 0; s_stepsTaken && k < StepCount; ++k)
        std::fprintf(file, ";cpu_%s;gpu_%s", kStepNames[k], kStepNames[k]);
    std::fprintf(file, "\n");
    for (std::size_t i = 0; i + 1 < s_rows.size(); ++i)         // the last frame has no end
    {
        const Row& row = s_rows[i];
        std::fprintf(file, "%d;%.4f;%.4f;%.4f;%.4f;%.4f;%.4f;%u;%u;%d;%.4f", row.tick, row.frame, row.render,
                     row.wait[WaitPresent], row.wait[WaitFence], row.gpu, row.slack, row.draws, row.triangles,
                     row.presented ? 1 : 0, row.thread * perCycle);
        for (unsigned int k = 0; s_stepsTaken && k < StepCount; ++k)
            std::fprintf(file, ";%.4f;%.4f", s_stepRows[i].processor[k], s_stepRows[i].gpu[k]);
        std::fprintf(file, "\n");
    }
    std::fclose(file);
}

void countDraw(unsigned int triangles)
{
    ++s_otherDraws;
    s_otherTriangles += triangles;
}

void beginFrame()
{
    const Clock::time_point now = Clock::now();
    ULONG64 cycles = 0;
    ::QueryThreadCycleTime(::GetCurrentThread(), &cycles);
    s_lastCounter = __rdtsc();
    if (!s_rows.empty())
    {
        s_rows.back().frame  = milliseconds(now - s_frameStart);
        s_rows.back().thread = static_cast<double>(cycles - s_threadCycles);
    }
    else
    {
        s_firstCounter = s_lastCounter;
        s_firstTime    = now;
    }
    s_threadCycles = cycles;
    s_frameStart = now;

    Row row   = {};
    row.tick  = readIntSetting("GSMeasureTick", -1);
    if (row.tick > s_lastTick || (s_seconds > 0.0f && milliseconds(now - s_firstTime) > s_seconds * 1000.0))
    {
        finish();
        return;
    }
    row.gpu   = -1.0f;
    row.slack = -1.0f;
    s_rows.push_back(row);
    if (g_steps)
    {
        s_stepRows.push_back(Steps());
        s_step      = StepShadows;
        s_stepStart = now;
    }
    countersNow(s_drawsBefore, s_trianglesBefore);

    for (; s_nextCommand < s_commands.size() && row.tick >= s_commands[s_nextCommand].tick; ++s_nextCommand)
    {
        std::string answer;
        reinterpret_cast<io::Console*>(mainConsole)->executeLine(s_commands[s_nextCommand].name + "\n", answer, false, false, false, false, false);
    }
    if (s_nextCapture < s_captures.size() && row.tick >= s_captures[s_nextCapture].tick)
        rendererRequestScreenDump(g_rendererBase, s_captures[s_nextCapture++].name);

    if (!s_queriesReady && !s_queriesRefused && device()->TestCooperativeLevel() == D3D_OK)
    {
        s_queriesReady   = createDeviceObjects();
        s_queriesRefused = !s_queriesReady;
    }
    if (!s_queriesReady)
        return;
    Slot& slot = currentSlot();
    collect(slot);                                              // eight frames old: ready
    slot.disjoint->Issue(kIssueBegin);
    slot.frequency->Issue(D3DISSUE_END);
    if (s_isolateGpu)
        fillGpu(slot);
    slot.stepsBegun = 0;
    slot.begin->Issue(D3DISSUE_END);
    s_slotOpen = true;
}

void beginStep(Step step)
{
    if (s_stepRows.empty())
        return;
    const Clock::time_point now = Clock::now();
    s_stepRows.back().processor[s_step] += milliseconds(now - s_stepStart);
    s_stepStart = now;
    s_step      = step;
    if (!s_slotOpen)
        return;
    Slot& slot = currentSlot();
    slot.step[step]->Issue(D3DISSUE_END);
    slot.stepsBegun |= 1u << step;
}

unsigned int submit()
{
    if (!g_enabled)
        return 2;
    if (g_steps)
        s_stepRows.back().processor[s_step] += milliseconds(Clock::now() - s_stepStart);
    Row& row = s_rows.back();
    if (s_slotOpen)
    {
        Slot& slot = currentSlot();
        slot.row   = static_cast<int>(s_rows.size()) - 1;
        s_slotOpen = false;
        slot.end->Issue(D3DISSUE_END);
        slot.disjoint->Issue(D3DISSUE_END);
        if (s_isolateGpu)
            row.slack = waitFiller(slot);
    }
    row.presented = static_cast<int>(s_rows.size()) % s_presentEvery == 0;
    return row.presented ? 2u : 3u;
}

void endFrame()
{
    Row& row = s_rows.back();
    row.render = milliseconds(Clock::now() - s_frameStart);
    unsigned int draws, triangles;
    countersNow(draws, triangles);
    row.draws     = draws - s_drawsBefore;
    row.triangles = triangles - s_trianglesBefore;
    if (s_slotOpen)                                             // nothing was presented: the slot is not read
        currentSlot().disjoint->Issue(D3DISSUE_END);
    s_slotOpen = false;
}

void addWait(WaitKind kind, bool begin)
{
    const Clock::time_point now = Clock::now();
    if (begin)
        s_waitStart = now;
    else if (!s_rows.empty())
        s_rows.back().wait[kind] += milliseconds(now - s_waitStart);
}

} // namespace measure
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
