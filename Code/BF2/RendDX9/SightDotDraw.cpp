// [CHOSEN, not recovered] docs/accessories.md, "What one sees in the glass" and "Lasers and lamps": drawn after the weapon in the player's hands.
// The marks of its sight are drawn in its view and with its depth, so that whatever of the sight is nearer than the glass hides them. What shines
// in the world comes first: it lies behind the weapon, and the game has asked already whether something else hides it.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/ModuleCommon.h"
#include "../../RendDX9Abi/Frontier.h"
#include "RendDX9Base.h"
#include "OwnPixelShader.h"
#include "ShaderLoading.h"
#include "Texture.h"
#include "../Core/DepthMode.h"
#include "../Core/EventManager.h"
#include "../Geom/Weather/WeatherFx.h"
#include "../RendMisc/IRenderView.h"
#include "../RendMisc/SightDot.h"
#include "../RendMisc/WeaponMarks.h"

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {

extern EventManager* eventManager;

namespace dx9rend {

IRenderView* rendererGetRenderView();
void sightDotRelease();

namespace {

// OwnPixelShader.h
const char kNightText[] =
    "sampler image : register(s0);\n"
    "sampler few : register(s1);     // what lies round the glass, four by four\n"
    "float4 look : register(c0);     // the highest gain, a number that changes with the time, how many grains across and down\n"
    "float4 tint : register(c1);\n"
    "float4 main(float2 at : TEXCOORD0) : COLOR\n"
    "{\n"
    "    const float3 eye = float3(0.3, 0.6, 0.1);\n"
    "    float mean = dot(tex2D(few, float2(0.25, 0.25)).rgb + tex2D(few, float2(0.75, 0.25)).rgb + tex2D(few, float2(0.25, 0.75)).rgb\n"
    "                   + tex2D(few, float2(0.75, 0.75)).rgb, 0.25 * eye);\n"
    "    float gain = min(look.x, 0.9 / (mean + 0.002));\n"
    "    float noise = frac(sin(dot(floor(at * look.zw), float2(12.9898, 78.233)) + look.y) * 437.585453);\n"
    "    float light = 1 - exp2(-gain * (dot(tex2D(image, at).rgb, eye) + 0.004 * (noise - 0.5)));     // bright places do not blind\n"
    "    light += (0.05 + 0.25 * light * (1 - light)) * (noise - 0.4);\n"
    "    return float4(tint.rgb * light, 1);\n"
    "}\n";
const DWORD kNight[] =
{
    0xFFFF0200, 0x05000051, 0xA00F0002, 0x3E800000, 0x3F400000, 0x3E800000, 0x3B03126F, 0x05000051,
    0xA00F0003, 0x3D99999A, 0x3E19999A, 0x3CCCCCCD, 0x3F666666, 0x05000051, 0xA00F0004, 0x414FD639,
    0x429C774C, 0x3E22F983, 0x3F000000, 0x05000051, 0xA00F0005, 0x40C90FDB, 0xC0490FDB, 0x43DACAF0,
    0x3B83126F, 0x05000051, 0xA00F0006, 0x3E99999A, 0x3F19999A, 0x3DCCCCCD, 0x3F800000, 0x05000051,
    0xA00F0007, 0x3D4CCCCD, 0xBECCCCCD, 0x00000000, 0x00000000, 0x05000051, 0xA00F0008, 0xB5D00D01,
    0xB7B60B61, 0x3B2AAAAB, 0x39888889, 0x05000051, 0xA00F0009, 0xBCAAAAAB, 0xBE000000, 0x3F800000,
    0x3F000000, 0x0200001F, 0x80000000, 0xB0030000, 0x0200001F, 0x90000000, 0xA00F0800, 0x0200001F,
    0x90000000, 0xA00F0801, 0x02000001, 0x80030000, 0xA0000002, 0x02000001, 0x80030001, 0xA0C90002,
    0x02000001, 0x80030002, 0xA0E40002, 0x02000001, 0x80030003, 0xA0550002, 0x03000042, 0x800F0000,
    0x80E40000, 0xA0E40801, 0x03000042, 0x800F0001, 0x80E40001, 0xA0E40801, 0x03000042, 0x800F0002,
    0x80E40002, 0xA0E40801, 0x03000042, 0x800F0003, 0x80E40003, 0xA0E40801, 0x03000042, 0x800F0004,
    0xB0E40000, 0xA0E40800, 0x03000002, 0x80070000, 0x80E40000, 0x80E40001, 0x03000002, 0x80070000,
    0x80E40002, 0x80E40000, 0x03000002, 0x80070000, 0x80E40003, 0x80E40000, 0x03000008, 0x80080004,
    0x80E40000, 0xA0E40003, 0x03000002, 0x80080004, 0x80FF0004, 0xA0FF0002, 0x02000006, 0x80080004,
    0x80FF0004, 0x03000005, 0x80080004, 0x80FF0004, 0xA0FF0003, 0x0300000A, 0x80010000, 0x80FF0004,
    0xA0000000, 0x03000005, 0x80010001, 0xB0000000, 0xA0AA0000, 0x03000005, 0x80020001, 0xB0550000,
    0xA0FF0000, 0x02000013, 0x80060000, 0x80D20001, 0x03000002, 0x80030001, 0x81C90000, 0x80E40001,
    0x02000001, 0x80030002, 0xA0E40004, 0x0400005A, 0x80080004, 0x80E40001, 0x80E40002, 0xA0550000,
    0x04000004, 0x80080004, 0x80FF0004, 0xA0AA0004, 0xA0FF0004, 0x02000013, 0x80080004, 0x80FF0004,
    0x04000004, 0x80080004, 0x80FF0004, 0xA0000005, 0xA0550005, 0x04000025, 0x80020001, 0x80FF0004,
    0xA0E40008, 0xA0E40009, 0x03000005, 0x80080004, 0x80550001, 0xA0AA0005, 0x02000013, 0x80080004,
    0x80FF0004, 0x03000002, 0x80020000, 0x80FF0004, 0xA1FF0004, 0x03000002, 0x80080004, 0x80FF0004,
    0xA0550007, 0x03000008, 0x80040000, 0x80E40004, 0xA0E40006, 0x04000004, 0x80020000, 0x80550000,
    0xA0FF0005, 0x80AA0000, 0x03000005, 0x80010000, 0x80550000, 0x81000000, 0x0200000E, 0x80010000,
    0x80000000, 0x03000002, 0x80010000, 0x81000000, 0xA0FF0006, 0x03000005, 0x80020000, 0x80000000,
    0xA0000002, 0x03000002, 0x80040000, 0x81000000, 0xA0FF0006, 0x04000004, 0x80020000, 0x80550000,
    0x80AA0000, 0xA0000007, 0x04000004, 0x80010000, 0x80550000, 0x80FF0004, 0x80000000, 0x03000005,
    0x80070000, 0x80000000, 0xA0E40001, 0x02000001, 0x80080000, 0xA0FF0006, 0x02000001, 0x800F0800,
    0x80E40000, 0x0000FFFF
};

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

// The picture as it is, for the one of a sight that looks into the night, and what lies round its glass, smaller and smaller, for how bright that is:
// such a device finds its gain by itself. It goes with the device of the renderer, and when no such sight has been used for a while.
const int kSteps = 4;                         // 32, 16, 8 and 4 to each side
struct Copy
{
    IDirect3DTexture9*     texture;
    IDirect3DSurface9*     surface;
    IDirect3DTexture9*     steps[kSteps];
    IDirect3DSurface9*     onSteps[kSteps];
    IDirect3DPixelShader9* shader;
    D3DSURFACE_DESC        made;
    int                    unused;
    bool                   failed;
} s_copy = {};

template <class T> void drop(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

// `around`: what lies round the glass, pixels.
bool copied(IDirect3DDevice9* device, const RECT& around)
{
    IDirect3DSurface9* target = 0;
    D3DSURFACE_DESC desc = {};
    if (FAILED(device->GetRenderTarget(0, &target)) || !target)
        return false;
    target->GetDesc(&desc);
    if (!s_copy.texture || desc.Width != s_copy.made.Width || desc.Height != s_copy.made.Height || desc.Format != s_copy.made.Format)
    {
        const bool same = s_copy.failed && desc.Width == s_copy.made.Width && desc.Height == s_copy.made.Height && desc.Format == s_copy.made.Format;
        sightDotRelease();
        s_copy.made = desc;
        s_copy.failed = same || FAILED(device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &s_copy.texture, 0))
                     || FAILED(s_copy.texture->GetSurfaceLevel(0, &s_copy.surface)) || !makePixelShader(device, kNight, kNightText, &s_copy.shader);
        for (int i = 0; i < kSteps && !s_copy.failed; ++i)
            s_copy.failed = FAILED(device->CreateTexture(32u >> i, 32u >> i, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &s_copy.steps[i], 0))
                         || FAILED(s_copy.steps[i]->GetSurfaceLevel(0, &s_copy.onSteps[i]));
    }
    s_copy.unused = 0;
    bool done = !s_copy.failed && SUCCEEDED(device->StretchRect(target, 0, s_copy.surface, 0, D3DTEXF_NONE));
    target->Release();
    for (int i = 0; i < kSteps && done; ++i)
        done = SUCCEEDED(device->StretchRect(i ? s_copy.onSteps[i - 1] : s_copy.surface, i ? 0 : &around, s_copy.onSteps[i], 0, D3DTEXF_LINEAR));
    return done;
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
    corner.z = bf2depth::reversed() ? 1.0f - at[2] / at[3] : modShaderRules().logDepth ? s_scale * std::log(1.0f + at[3]) : at[2] / at[3];
    corner.w = 1.0f / at[3];
    return true;
}

// The glass of a sight that looks into the night, and how.
struct Night { Shape shape; float gain, colour[3]; } s_night;

void shapeOfNight(const SightDot& dot, const D3DVIEWPORT9& screen, IRenderView& view, const Vec3& eye)
{
    sightdot::Edge edge[sightdot::kMostEdges];
    const int points = sightdot::glassOf(dot, eye, edge);
    for (int i = 0; i < points; ++i)
    {
        Corner& corner = s_night.shape.corners[i];
        if (!onScreen(screen, view, edge[i].way, corner))
            return;
        corner.colour = 0xFFFFFFFF;
    }
    s_night.shape.points = points;
    s_night.gain = dot.gain;
    s_night.colour[0] = dot.nightRed;
    s_night.colour[1] = dot.nightGreen;
    s_night.colour[2] = dot.nightBlue;
}

bool shapeOf(const SightDot& dot, const D3DVIEWPORT9& screen, IRenderView& view, Shape& shape)
{
    // The view is set by the place of the camera in the world: that is its "view matrix" here, and the inverse is what leads into its space.
    const float* const camera = view.getViewMatrixPtr()->m;
    const Vec3 eye = { camera[12], camera[13], camera[14] };
    if (dot.number == 0 && dot.gain > 0.0f)
        shapeOfNight(dot, screen, view, eye);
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

// Where a place in the world is on the screen, before nothing but the weapon in his hands.
bool placeOf(const D3DVIEWPORT9& screen, IRenderView& view, const Vec3& place, Corner& corner, float* pixels = 0)
{
    const float* const camera = view.getViewMatrixPtr()->m;
    const Vec3 way = { place.x - camera[12], place.y - camera[13], place.z - camera[14] };
    if (!onScreen(screen, view, way, corner))
        return false;
    if (pixels)                                 // of a metre there; `way` was made a little shorter
        *pixels = 0.98f * 0.5f * static_cast<float>(screen.Height) * view.getProjectionMatrixPtr()->m[5] * corner.w;
    corner.z = 0.9999f;                         // the depth was cleared before that weapon
    corner.w = 1.0f;
    corner.u = corner.v = 0.0f;
    return true;
}

// A round light, brightest in the middle.
void drawRound(IDirect3DDevice9* device, const Corner& middle, float radius, float red, float green, float blue)
{
    const int edges = 14;
    Corner fan[edges + 2];
    fan[0] = middle;
    fan[0].colour = D3DCOLOR_ARGB(255, part(red), part(green), part(blue));
    for (int i = 0; i <= edges; ++i)
    {
        const float turn = 6.2831853f * static_cast<float>(i) / static_cast<float>(edges);
        fan[i + 1] = middle;
        fan[i + 1].x += radius * std::cos(turn);
        fan[i + 1].y += radius * std::sin(turn);
        fan[i + 1].colour = 0xFF000000;
    }
    device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, edges, fan, sizeof(Corner));
}

void drawMark(IDirect3DDevice9* device, const D3DVIEWPORT9& screen, IRenderView& world, IRenderView& hands, WeaponMark mark)
{
    const float left = geom::weatherfx::leftOf(mark.at);                        // docs/weather.md: rain, snow and mist hide it as they hide him
    if (left < 0.01f)
        return;
    mark.red *= left;
    mark.green *= left;
    mark.blue *= left;
    const float least = static_cast<float>(screen.Height) / 1080.0f;            // a pixel of a screen of that height
    Corner at = {};
    float metre = 0.0f;
    if (!placeOf(screen, world, mark.at, at, &metre))
        return;
    const float size = metre * mark.size, most = (std::max)(mark.red, (std::max)(mark.green, mark.blue));
    if (mark.kind == WeaponMark::Dot)
    {
        const float radius = (std::max)(2.1f * least, size);
        drawRound(device, at, 4.5f * radius, 0.45f * mark.red, 0.45f * mark.green, 0.45f * mark.blue);
        drawRound(device, at, 1.6f * radius, mark.red + 0.6f * most, mark.green + 0.6f * most, mark.blue + 0.6f * most);
    }
    else if (mark.kind == WeaponMark::Glow)
    {
        const float radius = (std::min)((std::max)(2.0f * least, size), 0.35f * static_cast<float>(screen.Height));
        drawRound(device, at, radius, 0.7f * mark.red, 0.7f * mark.green, 0.7f * mark.blue);
        drawRound(device, at, 0.3f * radius, mark.red + 0.5f * most, mark.green + 0.5f * most, mark.blue + 0.5f * most);
    }
    else
    {
        Corner from = {};
        if (!placeOf(screen, mark.inHands ? hands : world, mark.from, from))
            return;
        const float x = at.x - from.x, y = at.y - from.y, length = std::sqrt(x * x + y * y), half = 0.9f * least;
        if (length < 1.0f)
            return;
        Corner line[4] = { from, from, at, at };
        for (int i = 0; i < 4; ++i)
        {
            const float side = i & 1 ? half : -half;
            line[i].x -= side * y / length;
            line[i].y += side * x / length;
            line[i].colour = i < 2 ? D3DCOLOR_ARGB(255, part(mark.red), part(mark.green), part(mark.blue)) : 0xFF000000;
        }
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, line, sizeof(Corner));
    }
}

} // anonymous namespace

void sightDotRelease()
{
    drop(s_copy.surface);
    drop(s_copy.texture);
    drop(s_copy.shader);
    for (int i = 0; i < kSteps; ++i)
    {
        drop(s_copy.onSteps[i]);
        drop(s_copy.steps[i]);
    }
    s_copy.made = D3DSURFACE_DESC();
}

void drawSightDot(IDirect3DDevice9* device, IRenderView* view)
{
    if (!::dice::hfe::eventManager || !device || !view)
        return;
    static Shape s_shapes[kSightDots];
    int shapes = 0;
    s_night.shape.points = 0;
    D3DVIEWPORT9 screen = {};
    WeaponMarks shining = {};
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kWeaponMarksEvent, &shining, 0.0f);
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
    IRenderView* const world = rendererGetRenderView();
    const int marks = world && shining.marks ? shining.count : 0;
    if (marks && !screen.Width)
    {
        flushRenderTargetsSeam();
        if (FAILED(device->GetViewport(&screen)))
            return;
    }
    if (!s_night.shape.points && s_copy.made.Width && ++s_copy.unused > 1200)
        sightDotRelease();
    IDirect3DStateBlock9* before = 0;
    if ((!shapes && !marks && !s_night.shape.points) || FAILED(device->CreateStateBlock(D3DSBT_ALL, &before)))
        return;
    static const DWORD states[][2] = {
        { D3DRS_ZENABLE, D3DZB_TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_DEPTHBIAS, 0 },
        { D3DRS_SLOPESCALEDEPTHBIAS, 0 }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE },
        { D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SHADEMODE, D3DSHADE_GOURAUD },
        { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0x7 },
        { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SEPARATEALPHABLENDENABLE, FALSE }, { D3DRS_BLENDOP, D3DBLENDOP_ADD },
        { D3DRS_SRCBLEND, D3DBLEND_ONE }, { D3DRS_DESTBLEND, D3DBLEND_ONE } };
    for (const DWORD (&state)[2] : states)
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
    static const DWORD samplers[][2] = {                                // outside the picture there is nothing
        { D3DSAMP_ADDRESSU, D3DTADDRESS_BORDER }, { D3DSAMP_ADDRESSV, D3DTADDRESS_BORDER }, { D3DSAMP_BORDERCOLOR, 0 },
        { D3DSAMP_MINFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_LINEAR },
        { D3DSAMP_SRGBTEXTURE, FALSE } };
    for (const DWORD (&state)[2] : samplers)
        device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
    static const DWORD stages[][3] = {
        { 0, D3DTSS_COLOROP, D3DTOP_SELECTARG2 }, { 0, D3DTSS_COLORARG1, D3DTA_TEXTURE }, { 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE },
        { 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2 }, { 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
        { 0, D3DTSS_TEXCOORDINDEX, 0 }, { 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE }, { 1, D3DTSS_COLOROP, D3DTOP_DISABLE },
        { 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE } };
    for (const DWORD (&stage)[3] : stages)
        device->SetTextureStageState(stage[0], static_cast<D3DTEXTURESTAGESTATETYPE>(stage[1]), stage[2]);
    device->SetStreamSourceFreq(0, 1);
    device->SetVertexShader(0);
    device->SetPixelShader(0);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    device->SetTexture(0, 0);
    for (int i = 0; i < marks; ++i)
        drawMark(device, screen, *world, *view, shining.marks[i]);

    // The world in the glass, brighter; what shines in it is part of it.
    RECT around = { static_cast<LONG>(screen.X + screen.Width), static_cast<LONG>(screen.Y + screen.Height), static_cast<LONG>(screen.X), static_cast<LONG>(screen.Y) };
    for (int i = 0; i < s_night.shape.points; ++i)
    {
        const Corner& corner = s_night.shape.corners[i];
        around.left = (std::max)(static_cast<LONG>(screen.X), (std::min)(around.left, static_cast<LONG>(corner.x)));
        around.top = (std::max)(static_cast<LONG>(screen.Y), (std::min)(around.top, static_cast<LONG>(corner.y)));
        around.right = (std::min)(static_cast<LONG>(screen.X + screen.Width), (std::max)(around.right, static_cast<LONG>(corner.x)));
        around.bottom = (std::min)(static_cast<LONG>(screen.Y + screen.Height), (std::max)(around.bottom, static_cast<LONG>(corner.y)));
    }
    if (s_night.shape.points && around.right - around.left > 1 && around.bottom - around.top > 1 && copied(device, around))
    {
        for (int i = 0; i < s_night.shape.points; ++i)
        {
            Corner& corner = s_night.shape.corners[i];
            corner.u = (corner.x + 0.5f) / static_cast<float>(s_copy.made.Width);
            corner.v = (corner.y + 0.5f) / static_cast<float>(s_copy.made.Height);
        }
        const float grains = 420.0f;            // from the lower edge of the screen to the upper one
        const float look[4] = { s_night.gain, static_cast<float>(GetTickCount() / 40u % 97u), grains * static_cast<float>(s_copy.made.Width) / static_cast<float>(s_copy.made.Height), grains };
        const float tint[4] = { s_night.colour[0], s_night.colour[1], s_night.colour[2], 1.0f };
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device->SetPixelShader(s_copy.shader);
        device->SetPixelShaderConstantF(0, look, 1);
        device->SetPixelShaderConstantF(1, tint, 1);
        device->SetTexture(0, s_copy.texture);
        device->SetTexture(1, s_copy.steps[kSteps - 1]);
        for (const DWORD (&state)[2] : samplers)
            device->SetSamplerState(1, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
        device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, static_cast<UINT>(s_night.shape.points - 2), s_night.shape.corners, sizeof(Corner));
        device->SetTexture(1, 0);
        device->SetPixelShader(0);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    }

    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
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
