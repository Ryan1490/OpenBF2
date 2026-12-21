// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#9.
#include "../BF2/Animation/BoneAnimation/ClipJobs.h"
#include "../BF2/Animation/BoneAnimation/BafSampler.h"
#include "../BF2/Platform/MsvcRand.h"
#include "animation_files.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>

using namespace dice::anim;
namespace jobs = dice::hfe::jobs;
using Request = ClipRequest<128>;

static bool forbidden(void*, float, PoseBuffer)
{
    std::abort();
}

struct Probe
{
    ClipSampler clip{nullptr, nullptr};
    std::thread::id thread;
    static bool run(void* raw, float time, PoseBuffer pose)
    {
        auto& self = *static_cast<Probe*>(raw);
        self.thread = std::this_thread::get_id();
        return self.clip.sample(time, pose);
    }
};

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    Fixtures files;
    auto* previous = io::fileManager;
    io::fileManager = &files;
    const int clips = argc - 1;
    const int count = clips * 8;
    std::unique_ptr<BoneAnimation[]> library(new BoneAnimation[clips + 1]);
    std::unique_ptr<Request[]> requests(new Request[count + 2]);
    std::unique_ptr<PoseStorage<128>[]> expected(new PoseStorage<128>[count]);
    std::vector<Probe> probes(count);
    for (int i = 0; i < clips; ++i)
        assert(library[i].load(argv[i + 1]));
    for (int i = 0; i < count; ++i)
    {
        auto& clip = library[i / 8];
        auto& job = requests[i];
        job.time = clip.length * float(i % 8) * 0.1875f;
        probes[i].clip = bafSampler(clip);
        assert(probes[i].clip.sample(job.time, expected[i].view()));
        assert(probes[i].clip.workerLocal());
        job.clip = i % 2 ? probes[i].clip :
            ClipSampler(&probes[i], &Probe::run, ClipSampler::WorkerLocal);
        clip.m_lastTime = -1;
    }
    auto& random = library[clips];
    assert(random.load(argv[1]));
    random.m_jitterChance = 10;
    requests[count].clip = bafSampler(random);
    requests[count + 1].clip = ClipSampler(&random, &forbidden);
    for (int threads : {1, 2, 4, 8, 16})
    {
        jobs::setThreads(threads);
        bf2crt::srand(17);
        const int next = bf2crt::rand();
        bf2crt::srand(17);
        for (int i = count; i < count + 2; ++i)
        {
            requests[i].sampled = true;
            requests[i].output.view().write(0, {0,0,0,1}, {0,0,0});
        }
        sampleClips(requests.get(), count + 2);
        assert(bf2crt::rand() == next);
        for (int i = count; i < count + 2; ++i)
            assert(!requests[i].sampled && !requests[i].output.view().valid(0));
        unsigned tracks = 0, remote = 0;
        for (int i = 0; i < count; ++i)
        {
            assert(requests[i].sampled && library[i / 8].m_lastTime == -1);
            if (!(i % 2))
            {
                assert(probes[i].thread != std::thread::id{});
                if (probes[i].thread != std::this_thread::get_id()) ++remote;
            }
            probes[i].thread = {};
            auto a = expected[i].view();
            auto b = requests[i].output.view();
            for (std::size_t j = 0; j < a.size(); ++j)
            {
                assert(a.valid(j) == b.valid(j));
                if (!a.valid(j)) continue;
                assert(!std::memcmp(a.rotation(j), b.rotation(j), sizeof(dice::hfe::Quat)));
                assert(!std::memcmp(a.translation(j), b.translation(j), sizeof(dice::hfe::Vec3)));
                ++tracks;
            }
        }
        if (threads == 1) assert(!remote);
        std::printf("threads=%d poses=%d tracks=%u offCaller=%u exact=OK exclusions=OK cache=OK\n",
                    threads, count, tracks, remote);
    }
    jobs::shutdown();
    io::fileManager = previous;
}
