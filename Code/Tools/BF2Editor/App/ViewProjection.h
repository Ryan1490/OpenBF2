// Code/Tools/BF2Editor/App/ViewProjection.h

// A world point to window pixels, for what the view's tools draw over the world (App/ViewportTools). Editor-only code (D3).
#ifndef BF2EDITOR_APP_VIEWPROJECTION_H
#define BF2EDITOR_APP_VIEWPROJECTION_H

#include "Framework/EditorConfig.h"

#include "imgui.h"

namespace bf2editor
{

// Through view * projection; false when it lies behind the camera.
inline bool project(const float viewProjection[16], const float p[3], float width, float height, ImVec2& out)
{
    const float* m = viewProjection;
    const float x = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12];
    const float y = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
    const float w = p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15];
    if (w < 0.05f)
        return false;
    out.x = (x / w * 0.5f + 0.5f) * width;
    out.y = (0.5f - y / w * 0.5f) * height;
    return true;
}

} // namespace bf2editor

#endif // BF2EDITOR_APP_VIEWPROJECTION_H
