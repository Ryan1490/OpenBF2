// [CHOSEN, not recovered] docs/weather.md
#ifdef BF2_IMAGE_RENDDX9

#include "CloudPictures.h"

#include "../../../RendDX9Abi/D3dx9Sdk.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace clouds {

namespace {

const float kRound = 1.0f / (2.0f * 900000.0f);     // the earth, smaller than it is: clouds go down to the horizon within thirty kilometres
const int   kFront = 64;                            // texels from one horizon to the other
const float kShadeHalf = 2600.0f;                   // metres
const float kJump = 500.0f;                         // metres that the camera cannot fly in one picture

struct Size { int side, parts, across, steps; };    // of a picture; into how many it is cut, how many of them beside each other
const Size kSizes[DetailCount] = { { 0, 0, 0, 0 }, { 512, 8, 4, 24 }, { 1024, 16, 4, 24 }, { 2048, 32, 8, 48 } };
const int  kShadeSides[DetailCount] = { 0, 256, 512, 512 };

struct Picture
{
    IDirect3DTexture9* texture;
    IDirect3DSurface9* surface;
    Vec3  eye;
    float drift[3];
};

struct State
{
    State() : detail(Flat), shape(0), detailShape(0), front(0), shadeTexture(0), shadeSurface(0), shadeSide(0), shaded(false), older(0),
              newer(1), making(2), part(0), number(0), any(false)
    {
        std::memset(pictures, 0, sizeof(pictures));
        std::memset(shadeAt, 0, sizeof(shadeAt));
    }

    Detail detail;
    IDirect3DVolumeTexture9* shape;
    IDirect3DVolumeTexture9* detailShape;
    IDirect3DTexture9* front;
    IDirect3DTexture9* shadeTexture;
    IDirect3DSurface9* shadeSurface;
    int   shadeSide;
    bool  shaded;                       // in this picture
    float shadeAt[3];
    Picture pictures[3];
    int   older, newer, making, part, number;
    bool  any;
    Field snapshot;                     // of the one that is being made
} g_state;

template <typename T> void releaseCom(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

void releaseShade()
{
    releaseCom(g_state.shadeSurface);
    releaseCom(g_state.shadeTexture);
    g_state.shadeSide = 0;
    g_state.shaded = false;
}

void releasePictures()
{
    for (Picture& picture : g_state.pictures)
    {
        releaseCom(picture.surface);
        releaseCom(picture.texture);
    }
    g_state.any = false;
}

IDirect3DVolumeTexture9* load(IDirect3DDevice9* device, const Volume& volume)
{
    IDirect3DVolumeTexture9* texture = 0;
    IDirect3DVolumeTexture9* result = 0;
    if (FAILED(device->CreateVolumeTexture(volume.across, volume.high, volume.across, 0, 0, D3DFMT_L8, D3DPOOL_SYSTEMMEM, &texture, 0)))
        return 0;
    Volume level = volume;
    for (DWORD i = 0; i < texture->GetLevelCount(); ++i)
    {
        if (i)
            level = smaller(level);
        D3DLOCKED_BOX box;
        if (FAILED(texture->LockBox(i, &box, 0, 0)))
        {
            texture->Release();
            return 0;
        }
        for (int z = 0; z < level.across; ++z)
            for (int y = 0; y < level.high; ++y)
                std::memcpy(static_cast<unsigned char*>(box.pBits) + z * box.SlicePitch + y * box.RowPitch,
                            &level.texels[(static_cast<size_t>(z) * level.high + y) * level.across], level.across);
        texture->UnlockBox(i);
    }
    if (SUCCEEDED(device->CreateVolumeTexture(volume.across, volume.high, volume.across, 0, 0, D3DFMT_L8, D3DPOOL_DEFAULT, &result, 0))
        && FAILED(device->UpdateTexture(texture, result)))
        releaseCom(result);
    texture->Release();
    return result;
}

// The weather from one horizon to the other: LevelsOver of the shader reads it.
void fillFront(const Field& field)
{
    D3DLOCKED_RECT locked;
    if (FAILED(g_state.front->LockRect(0, &locked, 0, D3DLOCK_DISCARD)))
        return;
    DWORD* const texels = static_cast<DWORD*>(locked.pBits);
    const float from = field.weather ? field.weather->state().after.from * 3.14159265f / 180.0f : 0.0f;
    for (int i = 0; i < kFront; ++i)
    {
        const float at = 2.0f * (i + 0.5f) / kFront - 1.0f;
        const float along = 3.0f * at / (1.0f - std::fabs(at));
        const float x = std::sin(from) * along, z = std::cos(from) * along;
        const weather::Levels levels = field.weather ? field.weather->levelsAt(x, z) : weather::Levels();
        const float fallen = field.weather ? field.weather->fallenAt(x, z) : 0.0f;
        const auto byte = [](float value) { return static_cast<DWORD>(std::max(0.0f, std::min(1.0f, value)) * 255.0f + 0.5f); };
        texels[i] = D3DCOLOR_ARGB(byte(fallen), byte(levels.cloud), byte(levels.storm), byte(std::max(levels.rain, levels.snow)));
    }
    g_state.front->UnlockRect(0);
}

void give(ID3DXEffect* effect, const char* name, float x, float y, float z, float w)
{
    const D3DXVECTOR4 value(x, y, z, w);
    effect->SetVector(name, &value);
}

// What both the pictures and the shade are worked out from.
void giveField(ID3DXEffect* effect, const Field& field, const Vec3& eye, const Vec3& sun)
{
    const float from = field.weather ? field.weather->state().after.from * 3.14159265f / 180.0f : 0.0f;
    give(effect, "CloudEye", eye.x, eye.y, eye.z, kRound);
    give(effect, "CloudLayer", field.base, field.thickness, 1.0f / field.thickness, field.loss);
    give(effect, "CloudDrift", field.drift[0], field.drift[1], field.drift[2], field.half > 0.0f ? 1.0f / field.half : 0.0f);
    give(effect, "CloudFrom", std::sin(from), std::cos(from), static_cast<float>(g_state.number % 61), 0.0f);
    give(effect, "CloudSun", sun.x, sun.y, sun.z, kShadeKeeps);
    effect->SetTexture("CloudShape", g_state.shape);
    effect->SetTexture("CloudDetail", g_state.detailShape);
    effect->SetTexture("CloudFront", g_state.front);
}

void drawPart(Canvas& canvas, int part)
{
    ID3DXEffect* const effect = canvas.effect();
    const Size& size = kSizes[g_state.detail];
    const int down = size.parts / size.across, column = part % size.across, row = part / size.across;
    // Clip space goes up, the rows of the picture down.
    give(effect, "CloudPart", 1.0f / size.across, 1.0f / down, (2.0f * column + 1.0f) / size.across - 1.0f, 1.0f - (2.0f * row + 1.0f) / down);
    canvas.square(size.steps > 24 ? "CloudMany" : "CloudFew");
}

void drawShade(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, float ground)
{
    const float step = 2.0f * kShadeHalf / g_state.shadeSide;
    const float x = std::floor(eye.x / step + 0.5f) * step, z = std::floor(eye.z / step + 0.5f) * step;
    canvas.target(g_state.shadeSurface);
    giveField(canvas.effect(), field, eye, sun);
    give(canvas.effect(), "CloudTexel", 1.0f / g_state.shadeSide, 1.0f / g_state.shadeSide, 0.0f, 0.0f);
    give(canvas.effect(), "CloudPart", 1.0f, 1.0f, 0.0f, 0.0f);
    give(canvas.effect(), "CloudShadeArea", x, z, kShadeHalf, ground);
    canvas.square("CloudShade");
    g_state.shadeAt[0] = 0.5f - x / (2.0f * kShadeHalf);
    g_state.shadeAt[1] = 0.5f - z / (2.0f * kShadeHalf);
    g_state.shadeAt[2] = 1.0f / (2.0f * kShadeHalf);
    g_state.shaded = true;
}

} // namespace

void release()
{
    releasePictures();
    releaseShade();
    releaseCom(g_state.shape);
    releaseCom(g_state.detailShape);
    releaseCom(g_state.front);
    g_state = State();
}

bool ready(Canvas& canvas, Detail detail, bool shade)
{
    IDirect3DDevice9* const device = canvas.device();
    if (!device || !canvas.effect())
        return false;
    if (!g_state.shape)
        g_state.shape = load(device, shapes());
    if (!g_state.detailShape)
        g_state.detailShape = load(device, details());
    if (!g_state.front)
        device->CreateTexture(kFront, 1, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_state.front, 0);
    if (!g_state.shape || !g_state.detailShape || !g_state.front)
        return false;
    if (detail != g_state.detail)
        releasePictures();
    g_state.detail = detail;
    for (Picture& picture : g_state.pictures)
        if (detail != Flat && !picture.texture)
        {
            const int side = kSizes[detail].side;
            if (FAILED(device->CreateTexture(side, side, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &picture.texture, 0))
                || FAILED(picture.texture->GetSurfaceLevel(0, &picture.surface)))
            {
                releasePictures();
                return false;
            }
        }
    const int side = shade ? kShadeSides[detail] : 0;
    if (side != g_state.shadeSide)
        releaseShade();
    if (side && !g_state.shadeTexture)
    {
        if (FAILED(device->CreateTexture(side, side, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_state.shadeTexture, 0))
            || FAILED(g_state.shadeTexture->GetSurfaceLevel(0, &g_state.shadeSurface)))
            releaseShade();
        else
            g_state.shadeSide = side;
    }
    return true;
}

void advance(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, float ground, bool again)
{
    fillFront(field);
    canvas.begin();
    if (g_state.shadeSide)
        drawShade(canvas, field, eye, sun, ground);
    if (g_state.detail != Flat)
    {
        const Size& size = kSizes[g_state.detail];
        const Picture& last = g_state.pictures[g_state.newer];
        const float x = eye.x - last.eye.x, y = eye.y - last.eye.y, z = eye.z - last.eye.z;
        if (x * x + y * y + z * z > kJump * kJump)
            again = true;
        const bool all = again || !g_state.any;
        if (all)
            g_state.part = 0;
        canvas.target(g_state.pictures[g_state.making].surface);
        give(canvas.effect(), "CloudTexel", 1.0f / size.side, 1.0f / size.side, 0.0f, 0.0f);
        do
        {
            Picture& picture = g_state.pictures[g_state.making];
            if (g_state.part == 0)
            {
                picture.eye = eye;
                std::memcpy(picture.drift, field.drift, sizeof(picture.drift));
                g_state.snapshot = field;
                ++g_state.number;
            }
            giveField(canvas.effect(), g_state.snapshot, picture.eye, sun);
            drawPart(canvas, g_state.part);
            if (++g_state.part == size.parts)
            {
                g_state.part = 0;
                const int free = g_state.older;
                g_state.older = all ? g_state.making : g_state.newer;
                g_state.newer = g_state.making;
                g_state.making = free;
                if (all)
                {
                    // Both are the same one now, and two are free.
                    g_state.making = (g_state.newer + 1) % 3;
                    g_state.any = true;
                }
                break;
            }
        } while (all);
    }
    canvas.end();
}

void drawSky(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, const float right[3], const float up[3],
             const float forward[3], const Colours& colours, const Flash* flashes, int count, int width, int height)
{
    ID3DXEffect* const effect = canvas.effect();
    const bool volume = g_state.detail != Flat;
    if (volume && !g_state.any)
        return;
    giveField(effect, field, eye, sun);
    give(effect, "CloudTexel", 1.0f / width, 1.0f / height, 0.0f, 0.0f);
    const D3DXVECTOR4 rays[3] = { D3DXVECTOR4(right[0], right[1], right[2], 0.0f), D3DXVECTOR4(up[0], up[1], up[2], 0.0f),
                                  D3DXVECTOR4(forward[0], forward[1], forward[2], 0.0f) };
    effect->SetVectorArray("WeatherRays", rays, 3);
    const float above = std::max(50.0f, field.base + 0.25f * field.thickness - eye.y);
    const float share = volume ? static_cast<float>(g_state.part) / kSizes[g_state.detail].parts : 0.0f;
    D3DXVECTOR4 shift[2] = { D3DXVECTOR4(0.0f, 0.0f, 0.0f, above), D3DXVECTOR4(0.0f, 0.0f, 0.0f, share) };
    for (int i = 0; i < 2 && volume; ++i)
    {
        const Picture& picture = g_state.pictures[i ? g_state.newer : g_state.older];
        shift[i].x = eye.x - picture.eye.x + field.drift[0] - picture.drift[0];
        shift[i].y = eye.y - picture.eye.y;
        shift[i].z = eye.z - picture.eye.z + field.drift[2] - picture.drift[2];
        effect->SetTexture(i ? "CloudNewer" : "CloudOlder", picture.texture);
    }
    effect->SetVectorArray("CloudShift", shift, 2);
    give(effect, "CloudSunLight", colours.sunLight[0], colours.sunLight[1], colours.sunLight[2],
         static_cast<float>(std::max(1, kSizes[g_state.detail].side)));
    give(effect, "CloudSkyLight", colours.skyLight[0], colours.skyLight[1], colours.skyLight[2], 0.0f);
    give(effect, "CloudHaze", colours.haze[0], colours.haze[1], colours.haze[2], colours.hazeShare);
    give(effect, "CloudHazeUp", colours.hazeUp, colours.glow[0], colours.glow[1], colours.glow[2]);
    D3DXVECTOR4 bright[2] = { D3DXVECTOR4(0.0f, 0.0f, 1.0f, 0.0f), D3DXVECTOR4(0.0f, 0.0f, 1.0f, 0.0f) };
    for (int i = 0; i < count; ++i)
    {
        const D3DXVECTOR4 one(flashes[i].x, flashes[i].z, 1.0f / (850.0f * 850.0f), flashes[i].light);
        if (one.w > bright[0].w)
        {
            bright[1] = bright[0];
            bright[0] = one;
        }
        else if (one.w > bright[1].w)
            bright[1] = one;
    }
    effect->SetVectorArray("CloudFlash", bright, 2);
    canvas.square(volume ? "CloudSky" : "CloudSheet");
}

IDirect3DTexture9* shade(float place[3])
{
    std::memcpy(place, g_state.shadeAt, sizeof(g_state.shadeAt));
    return g_state.shaded ? g_state.shadeTexture : 0;
}

} // namespace clouds
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
