// [CHOSEN, not recovered] docs/jobs.md.

#include "SoldierPoseBatch.h"

#if !DEDICATED

#include "Soldier.h"
#include "../IObjectTemplate.h"
#include "../../../Animation/BoneAnimation/BoneAnimation.h"
#include "../../../Animation/BoneAnimation/AnimationMemory.h"
#include "../../../Animation/BoneAnimation/Skeleton.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Core/Jobs.h"
#include "../../../Math/Mat4.h"
#include "../../../Scene/Object/VisualUpdateBatch.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;      // Core/Globals.cpp

namespace world {
namespace posebatch {
namespace {

// Below this many poses the run is computed here: waking the other threads would cost more.
const std::size_t kFewPoses = 4;

struct Waiting
{
    Soldier*         soldier;
    anim::Skeleton*  skeleton;
    Mat4             root;
    std::vector<int> usedBones;
    void*            geometry;
    IObject*         item;
    bool             hasTail;
};

// The main thread's alone. Entries past g_count keep their vectors for the next run.
std::vector<Waiting> g_waiting;
std::size_t          g_count = 0;
bool                 g_open = false;
// The soldier whose visual update runs, and the one whose next pose may wait.
const Soldier*       g_visual = 0;
const Soldier*       g_candidate = 0;

// BF2_POSE_LOG: one line a visual update that posed soldiers (docs/jobs.md).
struct Log
{
    std::FILE*         file;
    unsigned           lines;
    unsigned           poses;
    unsigned           waited;
    unsigned           shared;
    unsigned long long sum;
    double             ms;
    bool               timing;
    unsigned           checked;         // BF2_POSE_CHECK: since the start
    unsigned           different;
};
Log g_log = { 0, 0, 0, 0, 0, 0, 0.0, false, 0, 0 };

// BF2_POSE_CHECK: 0 off, 1 every run shared out is computed again one pose after another and compared, 2 the same with one
// bit of each run's first pose flipped first, which every run must then report.
int checking()
{
    static const int mode = std::getenv("BF2_POSE_CHECK") ? std::atoi(std::getenv("BF2_POSE_CHECK")) : 0;
    return mode;
}

// What Skeleton::transformUsedBones reads and writes of a skeleton.
struct Snapshot
{
    std::vector<Mat4>                       locals;
    std::vector<char>                       handleIndex;
    std::vector<char>                       enabled;
    std::vector<Mat4>                       transforms;
    std::vector<anim::Skeleton::IkHandle>   handles;
    std::vector<anim::Skeleton::ApplyStage> stages;

    void take(const anim::Skeleton& skeleton)
    {
        const std::size_t count = static_cast<std::size_t>(skeleton.m_boneCount);
        locals.resize(count);
        handleIndex.resize(count);
        enabled.resize(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            locals[i] = skeleton.m_bones[i].m_transform;
            handleIndex[i] = skeleton.m_bones[i].m_ikHandleIndex;
            enabled[i] = skeleton.m_bones[i].m_transformEnabled ? 1 : 0;
        }
        transforms.assign(skeleton.m_transforms, skeleton.m_transforms + count);
        handles = skeleton.m_ikHandles;
        stages = skeleton.m_pendingStages;
    }

    void put(anim::Skeleton& skeleton) const
    {
        for (std::size_t i = 0; i < locals.size(); ++i)
        {
            skeleton.m_bones[i].m_transform = locals[i];
            skeleton.m_bones[i].m_ikHandleIndex = handleIndex[i];
            skeleton.m_bones[i].m_transformEnabled = enabled[i] != 0;
            skeleton.m_transforms[i] = transforms[i];
        }
        skeleton.m_ikHandles = handles;
        skeleton.m_pendingStages = stages;
    }

    // Bit for bit. The stages are compared by their number: a pose consumes them.
    bool same(const Snapshot& other) const
    {
        return locals.size() == other.locals.size() && handles.size() == other.handles.size()
            && stages.size() == other.stages.size()
            && (locals.empty() || (std::memcmp(&locals[0], &other.locals[0], locals.size() * sizeof(Mat4)) == 0
                && std::memcmp(&transforms[0], &other.transforms[0], transforms.size() * sizeof(Mat4)) == 0
                && std::memcmp(&handleIndex[0], &other.handleIndex[0], handleIndex.size()) == 0
                && std::memcmp(&enabled[0], &other.enabled[0], enabled.size()) == 0))
            && (handles.empty() || std::memcmp(&handles[0], &other.handles[0],
                                               handles.size() * sizeof(anim::Skeleton::IkHandle)) == 0);
    }
};

bool openLog()
{
    const char* const path = std::getenv("BF2_POSE_LOG");
    if (path && *path)
        g_log.file = std::fopen(path, "a");
    if (g_log.file)
        std::fprintf(g_log.file, "run threads=%d\n", jobs::threads());
    return g_log.file != 0;
}

bool logging()
{
    static const bool on = openLog();
    return on;
}

void writeLog()
{
    if (!g_log.file || g_log.poses == 0)
        return;
    std::fprintf(g_log.file, "%u %u %u %016llx %.4f", g_log.poses, g_log.waited, g_log.shared, g_log.sum, g_log.ms);
    if (checking())
        std::fprintf(g_log.file, " %u %u", g_log.checked, g_log.different);
    std::fputc('\n', g_log.file);
    if ((++g_log.lines & 255u) == 0)
        std::fflush(g_log.file);
    g_log.poses = g_log.waited = g_log.shared = 0;
    g_log.sum = 0;
    g_log.ms = 0.0;
}

// The time under it, once when one lies within another.
class Timed
{
public:
    Timed() : m_counts(logging() && !g_log.timing)
    {
        if (m_counts)
        {
            g_log.timing = true;
            m_start = std::chrono::steady_clock::now();
        }
    }
    ~Timed()
    {
        if (m_counts)
        {
            g_log.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
            g_log.timing = false;
        }
    }

private:
    Timed(const Timed&);
    Timed& operator=(const Timed&);

    bool m_counts;
    std::chrono::steady_clock::time_point m_start;
};

bool waits(const anim::Skeleton* skeleton)
{
    for (std::size_t i = 0; i < g_count; ++i)
        if (g_waiting[i].skeleton == skeleton)
            return true;
    return false;
}

// Skeleton::transform calls it while poses wait: one of them is not posed again before its turn.
void beforeTransform(anim::Skeleton* skeleton)
{
    if (waits(skeleton))
        flush();
}

void transformRange(int begin, int end, int)
{
    // The animations' own frame caches are shared by every skeleton that samples them.
    anim::LocalFrameCache frames;
    for (int i = begin; i < end; ++i)
        g_waiting[i].skeleton->transformUsedBones(&g_waiting[i].root, g_waiting[i].usedBones);
}

// BF2_POSE_CHECK: the run shared out, then again one pose after another as without jobs; the second result stays.
void shareChecked(std::size_t count)
{
    std::vector<Snapshot> before(count);
    std::vector<Snapshot> shared(count);
    for (std::size_t i = 0; i < count; ++i)
        before[i].take(*g_waiting[i].skeleton);
    jobs::share(static_cast<int>(count), 1, &transformRange);
    for (std::size_t i = 0; i < count; ++i)
    {
        shared[i].take(*g_waiting[i].skeleton);
        before[i].put(*g_waiting[i].skeleton);
    }
    if (checking() == 2)
        reinterpret_cast<unsigned char*>(&shared[0].transforms[0])[0] ^= 1u;
    Snapshot alone;
    for (std::size_t i = 0; i < count; ++i)
    {
        g_waiting[i].skeleton->transformUsedBones(&g_waiting[i].root, g_waiting[i].usedBones);
        alone.take(*g_waiting[i].skeleton);
        ++g_log.checked;
        if (!alone.same(shared[i]))
            ++g_log.different;
    }
}

void hostBegin()
{
    g_open = jobs::threads() > 1;
}

void hostBefore(IObject* object)
{
    if (g_count == 0)
        return;
    const IObjectTemplate* const objectTemplate = object->getTemplate();
    if (!objectTemplate || objectTemplate->getClassID() != CID_SoldierTemplate)
        flush();
}

void hostEnd()
{
    flush();
    g_open = false;
    writeLog();
}

const VisualUpdateBatch g_host = { &hostBegin, &hostBefore, &hostEnd };

} // namespace

void registerHost()
{
    classManager->registerSimpleSingleton(std::string(kVisualUpdateBatchName),
                                          const_cast<VisualUpdateBatch*>(&g_host));
}

void unregisterHost()
{
    flush();
    g_open = false;
    if (g_log.file)
    {
        writeLog();
        std::fclose(g_log.file);
        g_log.file = 0;
    }
    classManager->unregisterSimpleSingleton(std::string(kVisualUpdateBatchName));
}

void beforeApply(const Soldier* soldier, bool thirdPersonVisual)
{
    g_candidate = thirdPersonVisual && g_visual == soldier ? soldier : 0;
    if (g_count == 0)
        return;
    if (!thirdPersonVisual)
    {
        flush();
        return;
    }
    for (std::size_t i = 0; i < g_count; ++i)
    {
        if (g_waiting[i].soldier == soldier)
        {
            flush();
            return;
        }
    }
}

bool defer(Soldier* soldier, anim::Skeleton* skeleton, const Mat4& root, std::vector<int>& usedBones)
{
    const bool candidate = g_candidate == soldier;
    g_candidate = 0;
    // A pose that draws random numbers keeps its place in their sequence.
    if (!candidate || !g_open || skeleton->pendingStagesDrawRandom())
        return false;
    if (waits(skeleton))
        flush();
    if (g_waiting.size() == g_count)
        g_waiting.push_back(Waiting());
    Waiting& waiting = g_waiting[g_count++];
    waiting.soldier = soldier;
    waiting.skeleton = skeleton;
    waiting.root = root;
    waiting.usedBones.swap(usedBones);
    // [CHOSEN, not recovered] #6: ownership transfer, not a new allocation.
    BF2_ANIM_RECORD(Deferred, 1, 0, 0, 0, waiting.usedBones.capacity());
    waiting.geometry = 0;
    waiting.item = 0;
    waiting.hasTail = false;
    anim::g_beforeSkeletonTransform = &beforeTransform;
    if (logging())
        ++g_log.waited;
    return true;
}

bool deferred(const Soldier* soldier)
{
    return g_count != 0 && g_waiting[g_count - 1].soldier == soldier && !g_waiting[g_count - 1].hasTail;
}

void setTail(void* geometry, IObject* item)
{
    Waiting& waiting = g_waiting[g_count - 1];
    waiting.geometry = geometry;
    waiting.item = item;
    waiting.hasTail = true;
}

void flush()
{
    const std::size_t count = g_count;
    if (count == 0)
        return;
    Timed timed;
    // From here nothing waits: what runs below poses and reads freely.
    g_count = 0;
    anim::g_beforeSkeletonTransform = 0;

    if (count < kFewPoses)
    {
        for (std::size_t i = 0; i < count; ++i)
            g_waiting[i].skeleton->transformUsedBones(&g_waiting[i].root, g_waiting[i].usedBones);
    }
    else
    {
        if (checking())
            shareChecked(count);
        else
            jobs::share(static_cast<int>(count), 1, &transformRange);
        if (logging())
            ++g_log.shared;
    }

    // Closed meanwhile: a pose asked for by what follows another is computed where it is asked, and g_waiting is left alone.
    const bool open = g_open;
    g_open = false;
    for (std::size_t i = 0; i < count; ++i)
    {
        const Waiting& waiting = g_waiting[i];
        if (waiting.hasTail)
            waiting.soldier->publishItemBones(waiting.skeleton, waiting.geometry, waiting.item, true);
    }
    g_open = open;
}

VisualUpdate::VisualUpdate(const Soldier* soldier)
    : m_outer(g_visual), m_counts(logging() && !g_log.timing)
{
    // Met again before its turn (a rag doll is applied ahead of the animations): its pose first.
    for (std::size_t i = 0; i < g_count; ++i)
    {
        if (g_waiting[i].soldier == soldier)
        {
            flush();
            break;
        }
    }
    g_visual = soldier;
    if (m_counts)
    {
        g_log.timing = true;
        m_start = std::chrono::steady_clock::now();
    }
}

VisualUpdate::~VisualUpdate()
{
    g_visual = m_outer;
    if (m_counts)
    {
        g_log.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
        g_log.timing = false;
    }
}

void posed(const anim::Skeleton* skeleton)
{
    if (!logging() || !skeleton || !skeleton->m_transforms)
        return;
    // FNV-1a over the bones; the sum of a visual update does not depend on the order of its poses.
    const unsigned char* const bytes = reinterpret_cast<const unsigned char*>(skeleton->m_transforms);
    const std::size_t size = static_cast<std::size_t>(skeleton->m_boneCount) * sizeof(Mat4);
    unsigned long long hash = 14695981039346656037ull;
    for (std::size_t i = 0; i < size; ++i)
        hash = (hash ^ bytes[i]) * 1099511628211ull;
    g_log.sum += hash;
    ++g_log.poses;
}

} // namespace posebatch
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
