// [CHOSEN, not recovered] The D3DX matrix functions that the portable code (Platform/Gfx/Metal/D3DXMath.cpp) lacks,
// for the Direct3D 11 renderer.
#include "D9Device.h"
#include <cmath>

extern "C" {
decltype(D3DXMatrixScaling) bf2d9_D3DXMatrixScaling;
decltype(D3DXMatrixTranslation) bf2d9_D3DXMatrixTranslation;
decltype(D3DXMatrixPerspectiveFovLH) bf2d9_D3DXMatrixPerspectiveFovLH;
}

D3DXMATRIX* WINAPI bf2d9_D3DXMatrixScaling(D3DXMATRIX* out, FLOAT sx, FLOAT sy, FLOAT sz)
{
    if (!out) return nullptr;
    *out = D3DXMATRIX();
    for (unsigned i = 0; i < 4; ++i)
        for (unsigned j = 0; j < 4; ++j) out->m[i][j] = 0.0f;
    out->m[0][0] = sx;
    out->m[1][1] = sy;
    out->m[2][2] = sz;
    out->m[3][3] = 1.0f;
    return out;
}

D3DXMATRIX* WINAPI bf2d9_D3DXMatrixTranslation(D3DXMATRIX* out, FLOAT x, FLOAT y, FLOAT z)
{
    if (!bf2d9_D3DXMatrixScaling(out, 1.0f, 1.0f, 1.0f)) return nullptr;
    out->m[3][0] = x;
    out->m[3][1] = y;
    out->m[3][2] = z;
    return out;
}

D3DXMATRIX* WINAPI bf2d9_D3DXMatrixPerspectiveFovLH(D3DXMATRIX* out, FLOAT fovy, FLOAT aspect, FLOAT zn, FLOAT zf)
{
    if (!bf2d9_D3DXMatrixScaling(out, 0.0f, 0.0f, 0.0f)) return nullptr;
    const float y = 1.0f / std::tan(fovy * 0.5f);
    out->m[0][0] = y / aspect;
    out->m[1][1] = y;
    out->m[2][2] = zf / (zf - zn);
    out->m[2][3] = 1.0f;
    out->m[3][2] = -zn * zf / (zf - zn);
    out->m[3][3] = 0.0f;
    return out;
}
