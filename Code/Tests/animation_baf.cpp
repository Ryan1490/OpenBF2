// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#8.
#include "../BF2/Animation/BoneAnimation/BoneAnimation.h"
#include "../BF2/IO/File/FileManager.h"
#include "../BF2/IO/Stream/MemStream.h"
#include <cassert>
#include <cstdio>
namespace dice { namespace anim { bool testBafBufferReleased(); }}
namespace io = dice::hfe::io;

struct Fixtures : io::FileManager
{
    io::IStream* open(const std::string& name, FileMode, FileAccess, unsigned int) override
    {
        const unsigned char valid[] = {
            4,0,0,0, 1,0, 7,0, 24,0,0,0, 15, 7,0,
            1,0,1,0, 1,0,2,0, 1,0,3,0, 1,0,4,0, 1,0,5,0, 1,0,6,0, 1,0,7,0
        };
        const unsigned char invalid[] = {5,0,0,0};
        auto* file = new io::MemStream;
        if (name == "valid")
            file->write(valid, sizeof(valid));
        else
            file->write(invalid, name == "short" ? 2 : 4);
        file->seek(io::SEEKORIGIN_BEGIN, 0);
        return static_cast<io::IMemStream*>(file);
    }
};

int main()
{
    Fixtures files;
    auto* previous = io::fileManager;
    io::fileManager = &files;
    dice::anim::BoneAnimation clip;
    assert(!clip.reload("valid"));
    assert(clip.load("valid") && clip.m_loaded && clip.length == 1);
    assert(clip.m_boneCount == 1 && clip.m_boneIds[0] == 7 && clip.m_boneIdToIndex[7] == 0);
    for (int i = 0; i < 7; ++i)
        assert(clip.m_compressed.boneData[0].samples[i] == i + 1);
    assert(clip.reload("valid") && clip.m_compressed.frameCount == 24);
    assert(clip.reload("invalid") && !clip.m_loaded);
#if BF2_ANIM_BAF_CLEANUP
    for (int i = 0; i < 128; ++i)
        assert(!clip.load("invalid") && dice::anim::testBafBufferReleased());
    assert(!clip.load("short"));
#endif
    const bool released = dice::anim::testBafBufferReleased();
    io::fileManager = previous;
    std::printf("samples=7 reload=legacy released=%d\n", int(released));
    return released == bool(BF2_ANIM_BAF_CLEANUP) ? 0 : 5;
}
