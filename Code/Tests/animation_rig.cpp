// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#9.
#include "../BF2/Animation/BoneAnimation/SkeletonDefinition.h"
#include "../BF2/IO/Stream/MemStream.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace dice::anim;
namespace io = dice::hfe::io;

int main(int argc, char** argv)
{
    Skeleton::BoneTemplate bones[4];
    for (int i = 0; i < 4; ++i)
    {
        bones[i].m_index = i;
        bones[i].m_nameId = short(10 + i);
    }
    bones[0].m_parentIndex = 3;
    bones[1].m_parentIndex = 0;
    bones[2].m_nameId = 10;
    SkeletonDefinition rig;
    assert(rig.bind(bones, 4) && rig.find(10) == 0 && rig.find(999) == -1);
    assert(rig.parent(1) == 0 && rig.parent(0) == 3 && rig.parent(3) == -1);
    bones[3].m_parentIndex = 1;
    assert(!rig.bind(bones, 4) && rig.size() == 0);
    bones[3].m_parentIndex = 4;
    assert(!rig.bind(bones, 4));
    bones[3].m_parentIndex = -1;
    bones[0].m_index = 1;
    assert(!rig.bind(bones, 4) && !rig.bind(nullptr, 1));
    std::puts("cycle=OK bounds=OK forward=OK duplicates=OK");
    for (int f = 1; f < argc; ++f)
    {
        std::ifstream input(argv[f], std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(input)), {});
        if (bytes.empty()) return 2;
        io::MemStream stream;
        stream.write(bytes.data(), unsigned(bytes.size()));
        stream.seek(io::SEEKORIGIN_BEGIN, 0);
        bool loaded = false;
        Skeleton native(argv[f], &loaded, static_cast<io::IMemStream*>(&stream));
        if (!loaded || !rig.bind(native.m_boneTemplates, native.m_boneCount)) return 3;
        std::vector<bool> visited(rig.size());
        for (int i : rig.order())
        {
            const auto& bone = native.m_boneTemplates[i];
            assert(!visited[i] && rig.parent(i) == bone.m_parentIndex);
            assert(rig.parent(i) < 0 || visited[rig.parent(i)]);
            assert(rig.find(bone.m_nameId) == native.getBoneIndex(bone.m_nameId));
            visited[i] = true;
        }
        assert(rig.order().size() == unsigned(native.m_boneCount));
        std::printf("ske=%d bones=%d parents=OK attachments=OK\n", f, native.m_boneCount);
    }
}
