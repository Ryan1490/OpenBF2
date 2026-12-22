// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#9.
#include "../BF2/Animation/BoneAnimation/BafSampler.h"
#include "../BF2/IO/File/FileManager.h"
#include "../BF2/IO/Stream/MemStream.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
using namespace dice::anim;
namespace io = dice::hfe::io;

struct Fixtures : io::FileManager
{
    io::IStream* open(const std::string& path, FileMode, FileAccess, unsigned int) override
    {
        std::ifstream input(path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(input)), {});
        assert(!bytes.empty());
        auto* file = new io::MemStream;
        file->write(bytes.data(), unsigned(bytes.size()));
        file->seek(io::SEEKORIGIN_BEGIN, 0);
        return static_cast<io::IMemStream*>(file);
    }
};

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    Fixtures files;
    auto* previous = io::fileManager;
    io::fileManager = &files;
    PoseStorage<128> storage;
    PoseStorage<1> small;
    auto pose = storage.view();
    unsigned valid = 0, missing = 0, samples = 0, single = 0;
    for (int f = 1; f < argc; ++f)
    {
        BoneAnimation reference, clip;
        auto sampler = bafSampler(clip);
        assert(!sampler.sample(0, pose));
        assert(reference.load(argv[f]) && clip.load(argv[f]));
        assert(!sampler.sample(0, small.view()));
        if (clip.m_compressed.frameCount == 1) ++single;
        for (bool loop : {false, true})
        {
            // The one-frame oracle uses native looping so neither endpoint
            // reads beyond the only stored sample, even at time zero.
            reference.looping = loop || reference.m_compressed.frameCount == 1;
            clip.looping = loop;
            reference.m_lastTime = clip.m_lastTime = -1;
            for (float t : {0.0f, 0.0125f, clip.length * 0.5f, clip.length, clip.length * 1.25f})
            {
                assert(sampler.sample(t, pose));
                ++samples;
                for (int i = 0; i < int(pose.size()); ++i)
                {
                    if (i > reference.m_maxBoneId || reference.m_boneIdToIndex[i] == 0xffff)
                    {
                        assert(!pose.valid(i));
                        ++missing;
                        continue;
                    }
                    dice::hfe::Quat q;
                    dice::hfe::Vec3 p;
                    const float oracleTime = !loop && clip.m_compressed.frameCount == 1 ? 0.0f : t;
                    reference.getValue(i, oracleTime, q, p, 1.0f);
                    assert(pose.valid(i));
                    if (std::memcmp(&q, pose.rotation(i), sizeof(q)) ||
                        std::memcmp(&p, pose.translation(i), sizeof(p)))
                    {
                        std::printf("mismatch clip=%d bone=%d time=%g frames=%d loop=%d\n",
                                    f, i, t, clip.m_compressed.frameCount, int(loop));
                        return 4;
                    }
                    ++valid;
                }
            }
        }
        clip.m_jitterChance = 1;
        assert(!sampler.sample(0, pose) && !pose.valid(0));
    }
    io::fileManager = previous;
    std::printf("clips=%d single=%u poses=%u tracks=%u absent=%u exact=OK\n",
                argc - 1, single, samples, valid, missing);
    return valid && missing ? 0 : 3;
}
