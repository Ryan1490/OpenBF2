// [CHOSEN, not recovered] docs/retail-fixes.md, "A client looks at what an event of the server names": the vectors that go over the wire as they are. No engine.
#include "../BF2/Core/Debug.h"
#include "../BF2/IO/BitStream.h"
#include "../BF2/IO/Measure.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

// The stream names it for a stream without a place to write to, which none of these is.
namespace dice {
namespace hfe {
Debug::Debug(DebugType, const std::string&, int, const std::string&) {}
Debug::~Debug() {}
} // namespace hfe
} // namespace dice

using dice::hfe::Vec3;
using dice::hfe::io::BitStream;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

bool same(const Vec3& a, const Vec3& b) { return std::memcmp(&a, &b, sizeof(a)) == 0; }

// As the server writes one that does not fit into the short forms: the selector 0 and three whole floats.
Vec3 overTheWire(const Vec3& value, const Vec3& reference, bool second)
{
    unsigned char bytes[64] = {};
    BitStream     stream(bytes, sizeof(bytes));
    unsigned int  selector = 0;
    stream.setWriteMode();
    stream.writeBits(&selector, second ? 3 : 2);
    stream.writeBits(&value.x, 32);
    stream.writeBits(&value.y, 32);
    stream.writeBits(&value.z, 32);
    stream.setReadMode();
    return second ? stream.readCompressedVector2(reference, 0.001f) : stream.readCompressedVector(reference, 0.001f);
}

} // anonymous namespace

int main()
{
    const float none = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    const Vec3  reference = { 12.0f, -3.0f, 700.0f };
    for (const bool second : { false, true })
    {
        for (const Vec3& good : { Vec3{ 0.0f, 0.0f, 0.0f }, Vec3{ -8192.0f, 1200.5f, 8192.0f }, Vec3{ 9.0e6f, -9.0e6f, 1.0e-30f } })
            check(same(overTheWire(good, reference, second), good), "a place and a speed that there can be come over as they are");
        for (const float wrong : { none, -none, endless, -endless, 3.0e38f, -1.0e9f })
            for (int axis = 0; axis < 3; ++axis)
            {
                Vec3 value = { 1.0f, 2.0f, 3.0f };
                (&value.x)[axis] = wrong;
                check(same(overTheWire(value, reference, second), reference), "for what is none there is the reference");
            }
    }
    check(dice::hfe::io::isMeasure(-359.0f) && !dice::hfe::io::isMeasure(none) && !dice::hfe::io::isMeasure(-endless), "the same for a number alone");

    std::printf(s_failed ? "bit stream measures: %d check(s) failed\n" : "bit stream measures: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
