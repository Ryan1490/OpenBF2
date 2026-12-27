// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#9.
#include "../BF2/Animation/BoneAnimation/PoseBuffer.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
using namespace dice::anim;
int main()
{
    PoseStorage<129> storage;
    auto pose = storage.view();
    assert(!pose.valid(0) && !pose.valid(128) && !pose.valid(129));
    dice::hfe::Quat q{0, 0, 0, 1}, out{};
    dice::hfe::Vec3 p{0, 0, 0}, pos{1, 2, 3};
    assert(!pose.read(0, out, pos) && pos.x == 1 && out.w == 0);
    assert(pose.write(0, q, p) && pose.read(0, out, pos) && out.w == 1 && pos.x == 0);
    assert(!pose.valid(1) && !pose.write(129, q, p));
    for (unsigned i = 0; i < 129; ++i)
    {
        q.x = -0.0f;
        p.y = float(i) * -0.125f;
        assert(pose.write(i, q, p));
        assert(reinterpret_cast<std::uintptr_t>(pose.rotation(i)) % 16 == 0);
        assert(reinterpret_cast<std::uintptr_t>(pose.translation(i)) % 16 == 0);
        assert(pose.read(i, out, pos));
        assert(std::memcmp(&q, &out, sizeof(q)) == 0 && std::memcmp(&p, &pos, sizeof(p)) == 0);
    }
    pose.clear();
    for (unsigned i = 0; i < 129; ++i)
        assert(!pose.valid(i) && !pose.rotation(i) && !pose.translation(i));
    std::printf("bones=129 alignment=16 identity=OK absent=OK roundtrip=OK bytes80=%zu\n",
                sizeof(PoseStorage<80>));
}
