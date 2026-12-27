#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11. Client render interval only.
#include "../../Math/Mat4.h"
#include <cmath>
namespace dice { namespace hfe { namespace visualturn {
struct Input { bool valid; float pending; };
inline Input& input() {
    static thread_local Input value{};
    return value;
}
// Row vectors. B' = Y * B, E' = E * inverse(Y), so E' * B' = E * B.
// The parent pivot stays fixed. Include the eye offset as well as its axes.
inline void rotate(Mat4& body,Mat4& eye,float c,float s)
{
    for (int i=0;i<3;++i) {
        const float x=body.m[i], z=body.m[8+i];
        body.m[i]=c*x-s*z; body.m[8+i]=s*x+c*z;
    }
    for (int i=0;i<16;i+=4) {
        const float x=eye.m[i], z=eye.m[i+2];
        eye.m[i]=c*x-s*z; eye.m[i+2]=s*x+c*z;
    }
}
}}}
