// Code/Tools/BF2Editor/App/NavmeshPicture.cpp - see NavmeshPicture.h. Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "App/NavmeshPicture.h"

#include "App/LevelNavmesh.h"

#include "AI/AIDLL/AI/Navmesh/NavmeshPaint.h"

#include <d3d9.h>

#include <algorithm>
#include <cstring>

namespace bf2editor
{

namespace
{
const size_t kBatch = 20000;            // triangles in one call
}

NavmeshPicture::NavmeshPicture()
    : m_body(-1)
    , m_main(0)
    , m_isCut(false)
    , m_version(0)
    , m_distance(0.0f)
    , m_eye()
    , m_view()
    , m_projection()
    , m_aimed(false)
{
}

void NavmeshPicture::aim(const LevelNavmesh& mesh, int body, float distance, const float eye[3], const float view[16],
                         const float projection[16])
{
    m_aimed = body >= 0 && mesh.state() == LevelNavmesh::Ready;
    if (!m_aimed)
        return;
    std::memcpy(m_view, view, sizeof(m_view));
    std::memcpy(m_projection, projection, sizeof(m_projection));
    const float x = eye[0] - m_eye[0], y = eye[1] - m_eye[1], z = eye[2] - m_eye[2];
    const int main = mesh.zoneOfFlags(body);
    if (body == m_body && main == m_main && mesh.version() == m_version && distance == m_distance
        && x * x + y * y + z * z < distance * distance * 0.01f)
        return;
    m_body = body;
    m_main = main;
    m_version = mesh.version();
    m_distance = distance;
    std::copy(eye, eye + 3, m_eye);
    const dice::hfe::Vec3 around = { eye[0], eye[1], eye[2] };
    std::vector<dice::hfe::Vec3> corners;
    std::vector<unsigned int> colours;
    m_isCut = !dice::hfe::ai::paintNavmesh(mesh.store(body), main, around, distance, corners, colours);
    m_corners.resize(corners.size());
    for (size_t i = 0; i < corners.size(); ++i)
    {
        const Corner corner = { corners[i].x, corners[i].y, corners[i].z, colours[i / 3] };
        m_corners[i] = corner;
    }
}

void NavmeshPicture::draw(IDirect3DDevice9* device)
{
    if (!m_aimed || m_corners.empty() || !device)
        return;
    m_aimed = false;
    IDirect3DStateBlock9* before = 0;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &before)))
        return;
    // Some drivers leave the transforms out of a state block.
    D3DMATRIX world, view, projection;
    device->GetTransform(D3DTS_WORLD, &world);
    device->GetTransform(D3DTS_VIEW, &view);
    device->GetTransform(D3DTS_PROJECTION, &projection);

    static const D3DMATRIX kHere = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } } };
    device->SetTransform(D3DTS_WORLD, &kHere);
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(m_view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(m_projection));
    device->SetVertexShader(0);
    device->SetPixelShader(0);
    device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    device->SetTexture(0, 0);
    static const DWORD kStates[][2] = {
        { D3DRS_ZENABLE, D3DZB_TRUE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL },
        { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA },
        { D3DRS_BLENDOP, D3DBLENDOP_ADD }, { D3DRS_SEPARATEALPHABLENDENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE },
        { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_LIGHTING, FALSE }, { D3DRS_FOGENABLE, FALSE },
        { D3DRS_STENCILENABLE, FALSE }, { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 },
        { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SHADEMODE, D3DSHADE_FLAT }, { D3DRS_SRGBWRITEENABLE, FALSE },
        { D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE },
    };
    for (size_t i = 0; i < sizeof(kStates) / sizeof(kStates[0]); ++i)
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(kStates[i][0]), kStates[i][1]);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    for (size_t from = 0; from < triangles(); from += kBatch)
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(std::min(kBatch, triangles() - from)), &m_corners[from * 3],
                                sizeof(Corner));

    device->SetTransform(D3DTS_WORLD, &world);
    device->SetTransform(D3DTS_VIEW, &view);
    device->SetTransform(D3DTS_PROJECTION, &projection);
    before->Apply();
    before->Release();
}

} // namespace bf2editor
