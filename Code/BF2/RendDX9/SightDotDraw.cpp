// [CHOSEN, not recovered] docs/accessories.md, "What one sees in the glass": drawn after the weapon in the player's hands, in its view and with
// its depth, so that whatever of the sight is nearer than the glass hides it.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/ModuleCommon.h"
#include "../../RendDX9Abi/Frontier.h"
#include "RendDX9Base.h"
#include "ShaderLoading.h"
#include "Texture.h"
#include "../Core/EventManager.h"
#include "../RendMisc/IRenderView.h"
#include "../RendMisc/SightDot.h"

#include <d3d9.h>

#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {

extern EventManager* eventManager;

namespace dx9rend {

namespace {

// Those of the last sights stay: a weapon is raised and lowered all the time.
EngineTexture* picture(const std::string& name)
{
    static std::vector<std::pair<std::string, EngineTexture*> > s_kept;
    for (const std::pair<std::string, EngineTexture*>& one : s_kept)
        if (one.first == name)
            return one.second;
    if (s_kept.size() >= 4 * kSightDots)
    {
        if (s_kept.front().second)
            textureReleaseRef(s_kept.front().second);
        s_kept.erase(s_kept.begin());
    }
    s_kept.push_back(std::make_pair(name, static_cast<EngineTexture*>(textureManagerGetTexture(name))));
    return s_kept.back().second;
}

// OPENBF2_MENU_TRACE: what became of a picture, when that changes.
void told(int number, int state, const char* what, const char* texture, float x = 0.0f, float y = 0.0f, float size = 0.0f)
{
    static const bool s_traced = std::getenv("OPENBF2_MENU_TRACE") != 0;
    static int s_states[kSightDots] = {};
    if (!s_traced || state == s_states[number])
        return;
    s_states[number] = state;
    ::renddx9abi::logf("Sight dot: %s %s at %.1f %.1f, %.1f pixels", what, texture, x, y, size);
}

DWORD part(float value) { return static_cast<DWORD>(255.0f * (value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value) + 0.5f); }

struct Corner { float x, y, z, w; D3DCOLOR colour; float u, v; };
struct Shape
{
    Corner                 corners[sightdot::kMostEdges];
    int                    points;
    IDirect3DBaseTexture9* texture;
};

// Where a way from the eye is on the screen; false: behind him. Ways, not places in the world: four kilometres from its middle a place is a
// quarter of a millimetre off, and the picture would jump by some pixels.
bool onScreen(const D3DVIEWPORT9& screen, IRenderView& view, const Vec3& way, Corner& corner)
{
    const float* const v = view.getInverseViewMatrixPtr()->m;
    const float* const p = view.getProjectionMatrixPtr()->m;
    float seen[3], at[4];
    for (int k = 0; k < 3; ++k)
        seen[k] = 0.98f * (way.x * v[k] + way.y * v[4 + k] + way.z * v[8 + k]);             // before the glass
    for (int k = 0; k < 4; ++k)
        at[k] = seen[0] * p[k] + seen[1] * p[4 + k] + seen[2] * p[8 + k] + p[12 + k];
    if (at[3] < 0.005f)
        return false;
    corner.x = screen.X + 0.5f * (1.0f + at[0] / at[3]) * screen.Width - 0.5f;
    corner.y = screen.Y + 0.5f * (1.0f - at[1] / at[3]) * screen.Height - 0.5f;
    // As the weapon has written it: where the mod's shaders write a logarithmic depth the whole weapon is nearer than any depth of the
    // projection, and what is behind the glass would hide the picture.
    static const float s_scale = 1.0f / std::log(10001.0f);
    corner.z = modShaderRules().logDepth ? s_scale * std::log(1.0f + at[3]) : at[2] / at[3];
    corner.w = 1.0f / at[3];
    return true;
}

bool shapeOf(const SightDot& dot, const D3DVIEWPORT9& screen, IRenderView& view, Shape& shape)
{
    // The view is set by the place of the camera in the world: that is its "view matrix" here, and the inverse is what leads into its space.
    const float* const camera = view.getViewMatrixPtr()->m;
    const Vec3 eye = { camera[12], camera[13], camera[14] };
    const EngineTexture* const texture = picture(dot.texture);
    if (!texture || !texture->baseTexture)
    {
        told(dot.number, 1, "no picture,", dot.texture);
        return false;
    }
    sightdot::Edge edge[sightdot::kMostEdges];
    shape.points = sightdot::seen(dot, eye, texture->height ? static_cast<float>(texture->width) / static_cast<float>(texture->height) : 1.0f, edge);
    if (!shape.points)
    {
        told(dot.number, 2, "not before his eye,", dot.texture);
        return false;
    }
    shape.texture = texture->baseTexture;
    for (int i = 0; i < shape.points; ++i)
    {
        Corner& corner = shape.corners[i];
        if (!onScreen(screen, view, edge[i].way, corner))
            return false;
        corner.colour = D3DCOLOR_ARGB(255, part(dot.red), part(dot.green), part(dot.blue));
        corner.u = edge[i].u;
        corner.v = edge[i].v;
    }
    const Vec3 ahead = { dot.glass.m[8], dot.glass.m[9], dot.glass.m[10] };
    Corner middle = {};
    if (onScreen(screen, view, ahead, middle))
        told(dot.number, 3, "drawn,", dot.texture, middle.x, middle.y, 0.5f * dot.across * view.getProjectionMatrixPtr()->m[5] * screen.Height);
    return true;
}

} // anonymous namespace

void drawSightDot(IDirect3DDevice9* device, IRenderView* view)
{
    if (!::dice::hfe::eventManager || !device || !view)
        return;
    static Shape s_shapes[kSightDots];
    int shapes = 0;
    D3DVIEWPORT9 screen = {};
    for (int number = 0; number < kSightDots; ++number)
    {
        SightDot dot = {};
        dot.number = number;
        ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kSightDotEvent, &dot, 0.0f);
        if (!dot.texture[0])
        {
            told(number, 0, "none", "");
            break;
        }
        if (number == 0)
        {
            flushRenderTargetsSeam();
            if (FAILED(device->GetViewport(&screen)))
                return;
        }
        if (shapeOf(dot, screen, *view, s_shapes[shapes]))
            ++shapes;
    }
    IDirect3DStateBlock9* before = 0;
    if (!shapes || FAILED(device->CreateStateBlock(D3DSBT_ALL, &before)))
        return;
    static const DWORD states[][2] = {
        { D3DRS_ZENABLE, D3DZB_TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_DEPTHBIAS, 0 },
        { D3DRS_SLOPESCALEDEPTHBIAS, 0 }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE },
        { D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SCISSORTESTENABLE, FALSE },
        { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0x7 }, { D3DRS_ALPHABLENDENABLE, TRUE },
        { D3DRS_SEPARATEALPHABLENDENABLE, FALSE }, { D3DRS_BLENDOP, D3DBLENDOP_ADD }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA },
        { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA } };
    for (const DWORD (&state)[2] : states)
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
    static const DWORD samplers[][2] = {                                // outside the picture there is nothing
        { D3DSAMP_ADDRESSU, D3DTADDRESS_BORDER }, { D3DSAMP_ADDRESSV, D3DTADDRESS_BORDER }, { D3DSAMP_BORDERCOLOR, 0 },
        { D3DSAMP_MINFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_LINEAR },
        { D3DSAMP_SRGBTEXTURE, FALSE } };
    for (const DWORD (&state)[2] : samplers)
        device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
    static const DWORD stages[][3] = {
        { 0, D3DTSS_COLOROP, D3DTOP_MODULATE }, { 0, D3DTSS_COLORARG1, D3DTA_TEXTURE }, { 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE },
        { 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE }, { 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
        { 0, D3DTSS_TEXCOORDINDEX, 0 }, { 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE }, { 1, D3DTSS_COLOROP, D3DTOP_DISABLE },
        { 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE } };
    for (const DWORD (&stage)[3] : stages)
        device->SetTextureStageState(stage[0], static_cast<D3DTEXTURESTAGESTATETYPE>(stage[1]), stage[2]);
    device->SetStreamSourceFreq(0, 1);
    device->SetVertexShader(0);
    device->SetPixelShader(0);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    for (int i = 0; i < shapes; ++i)
    {
        device->SetTexture(0, s_shapes[i].texture);
        device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, static_cast<UINT>(s_shapes[i].points - 2), s_shapes[i].corners, sizeof(Corner));
    }
    before->Apply();
    before->Release();
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
