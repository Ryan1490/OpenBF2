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
const float kJump = 500.0f;                         // metres that the camera cannot fly from one picture to the next
const float kLost = 3000.0f;                        // from where the clouds were drawn: they look like nothing any more
const float kNearClouds = 200.0f;                   // metres under them: from here on there is a picture of what is below them
const float kAmong = 120.0f;                        // metres from where they begin to where no other air is before them
const float kTops = 0.7f;                           // most of them reach up to here, of the depth of the layer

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

enum Side { Above, Below, SideCount };              // the horizon

struct Half                             // of the sky: the last two pictures, and the one that is being made
{
    Half() : older(0), newer(1), making(2), part(0), number(0), any(false) { std::memset(pictures, 0, sizeof(pictures)); }

    Picture pictures[3];
    int   older, newer, making, part;
    int   number;                       // of the one that is being made
    bool  any;
    Field snapshot;                     // of the one that is being made
};

struct State
{
    State() : asked(Flat), detail(Flat), lacks(false), shape(0), detailShape(0), front(0), ground(), groundSurface(0), landNumber(0), shadeSide(0),
              number(0), eye(), eyeKnown(false) {}

    Detail asked, detail;               // the second is what there is room for
    bool   lacks;                       // there is no room for what they all need, until the device is reset
    IDirect3DVolumeTexture9* shape;
    IDirect3DVolumeTexture9* detailShape;
    IDirect3DTexture9* front;
    Ground ground;
    IDirect3DSurface9* groundSurface;
    unsigned landNumber;                // of the level that it shows
    int   shadeSide;
    Half  halves[SideCount];
    int   number;                       // of pictures so far
    Vec3  eye;                          // of the call before
    bool  eyeKnown;
} g_state;

template <typename T> void releaseCom(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

void releasePictures()
{
    for (Half& half : g_state.halves)
    {
        for (Picture& picture : half.pictures)
        {
            releaseCom(picture.surface);
            releaseCom(picture.texture);
        }
        half = Half();
    }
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

// As a texture with half as many bits holds it. Nothing here is smaller than a thousandth or larger than some thousands.
unsigned short halved(float value)
{
    union { float number; unsigned bits; } one;
    one.number = value;
    const unsigned sign = one.bits >> 16 & 0x8000u;
    const int power = static_cast<int>(one.bits >> 23 & 255u) - 112;
    return static_cast<unsigned short>(power <= 0 ? sign : power >= 31 ? sign | 0x7BFFu : sign | power << 10 | (one.bits >> 13 & 1023u));
}

// Hollows in red, the level in green.
bool showLand(IDirect3DDevice9* device, const weather::Land& land)
{
    const int side = weather::kLandSide;
    IDirect3DTexture9* staging = 0;
    IDirect3DSurface9* from = 0;
    D3DLOCKED_RECT locked = {};
    bool good = SUCCEEDED(device->CreateTexture(side, side, 1, 0, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &staging, 0))
             && SUCCEEDED(staging->GetSurfaceLevel(0, &from)) && SUCCEEDED(from->LockRect(&locked, 0, 0));
    if (good)
    {
        const float* texel = &land.texels()[0];
        for (int z = 0; z < side; ++z)
        {
            unsigned short* to = reinterpret_cast<unsigned short*>(static_cast<char*>(locked.pBits) + z * locked.Pitch);
            for (int x = 0; x < side; ++x, texel += 2, to += 4)
            {
                to[0] = halved(texel[0]);
                to[1] = halved(texel[1]);
                to[2] = to[3] = 0;
            }
        }
        from->UnlockRect();
        const POINT corner = { 0, 0 };
        good = SUCCEEDED(device->UpdateSurface(from, 0, g_state.groundSurface, &corner));
    }
    releaseCom(from);
    releaseCom(staging);
    return good;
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

} // namespace

void giveShapes(ID3DXEffect* effect, const Field& field)
{
    give(effect, "CloudLayer", field.base, field.thickness, 1.0f / field.thickness, field.loss);
    give(effect, "CloudDrift", field.drift[0], field.drift[1], field.drift[2], field.half > 0.0f ? 1.0f / field.half : 0.0f);
    effect->SetTexture("CloudShape", g_state.shape);
    effect->SetTexture("CloudDetail", g_state.detailShape);
}

namespace {

// What both the pictures and the shade are worked out from.
void giveField(ID3DXEffect* effect, const Field& field, const Vec3& eye, const Vec3& sun, int number)
{
    const float from = field.weather ? field.weather->state().after.from * 3.14159265f / 180.0f : 0.0f;
    giveShapes(effect, field);
    give(effect, "CloudEye", eye.x, eye.y, eye.z, kRound);
    give(effect, "CloudFrom", std::sin(from), std::cos(from), static_cast<float>(number % 61), 0.0f);
    give(effect, "CloudAir", field.air[0], field.air[1], 0.0f, field.air[2]);
    give(effect, "CloudSun", sun.x, sun.y, sun.z, kShadeKeeps);
    effect->SetTexture("CloudFront", g_state.front);
}

void drawPart(Canvas& canvas, Side side, int part)
{
    ID3DXEffect* const effect = canvas.effect();
    const Size& size = kSizes[g_state.detail];
    const int down = size.parts / size.across, column = part % size.across, row = part / size.across;
    // Clip space goes up, the rows of the picture down.
    give(effect, "CloudPart", 1.0f / size.across, 1.0f / down, (2.0f * column + 1.0f) / size.across - 1.0f, 1.0f - (2.0f * row + 1.0f) / down);
    static const char* const kTechniques[SideCount][2] = { { "CloudFew", "CloudMany" }, { "CloudFewBelow", "CloudManyBelow" } };
    canvas.square(kTechniques[side][size.steps > 24]);
}

// The next part of a picture; `all`: a whole one, and nothing of the others is any good.
void advanceHalf(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, Side side, bool all)
{
    Half& half = g_state.halves[side];
    const Size& size = kSizes[g_state.detail];
    if (all)
        half.part = 0;
    canvas.target(half.pictures[half.making].surface);
    give(canvas.effect(), "CloudTexel", 1.0f / size.side, 1.0f / size.side, 0.0f, 0.0f);
    do
    {
        Picture& picture = half.pictures[half.making];
        if (half.part == 0)
        {
            picture.eye = eye;
            std::memcpy(picture.drift, field.drift, sizeof(picture.drift));
            half.snapshot = field;
            half.number = ++g_state.number;
        }
        giveField(canvas.effect(), half.snapshot, picture.eye, sun, half.number);
        drawPart(canvas, side, half.part);
        if (++half.part == size.parts)
        {
            half.part = 0;
            half.older = all || !half.any ? half.making : half.newer;           // alone it is both
            half.newer = half.making;
            half.making = 0;
            while (half.making == half.older || half.making == half.newer)      // what is shown stays as it is
                ++half.making;
            half.any = true;
            return;
        }
    } while (all);
}

bool allocate(IDirect3DDevice9* device, Half& half, int side)
{
    for (Picture& picture : half.pictures)
        if (!picture.texture
            && (FAILED(device->CreateTexture(side, side, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &picture.texture, 0))
                || FAILED(picture.texture->GetSurfaceLevel(0, &picture.surface))))
            return false;
    return true;
}

void drawShade(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, float ground)
{
    const float step = 2.0f * kShadeHalf / g_state.shadeSide;
    const float x = std::floor(eye.x / step + 0.5f) * step, z = std::floor(eye.z / step + 0.5f) * step;
    // The square beside the level's, in the corner of the texture.
    const float all = static_cast<float>(kGroundSide), share = g_state.shadeSide / all;
    const float left = weather::kLandSide / all;
    canvas.target(g_state.groundSurface);
    giveField(canvas.effect(), field, eye, sun, g_state.number);
    give(canvas.effect(), "CloudTexel", 1.0f / g_state.shadeSide, 1.0f / g_state.shadeSide, 0.0f, 0.0f);
    give(canvas.effect(), "CloudPart", share, share, 2.0f * left + share - 1.0f, 1.0f - share);
    give(canvas.effect(), "CloudShadeArea", x, z, kShadeHalf, ground);
    canvas.square("CloudShade");
    Ground& to = g_state.ground;
    to.half = 0.5f * share;
    to.middle[0] = left + to.half;
    to.middle[1] = to.half;
    to.shade[2] = share / (2.0f * kShadeHalf);
    to.shade[0] = to.middle[0] - x * to.shade[2];
    to.shade[1] = to.middle[1] - z * to.shade[2];
}

} // namespace

void release()
{
    releasePictures();
    releaseCom(g_state.groundSurface);
    releaseCom(g_state.ground.texture);
    releaseCom(g_state.shape);
    releaseCom(g_state.detailShape);
    releaseCom(g_state.front);
    g_state = State();
}

bool ready(Canvas& canvas, Detail detail, bool shade, bool flies)
{
    IDirect3DDevice9* const device = canvas.device();
    if (!device || !canvas.effect() || g_state.lacks)
        return false;
    if ((!g_state.shape || !g_state.detailShape) && !shapesMade())
        return false;                       // a clear sky as long as that takes
    if (!g_state.shape)
        g_state.shape = load(device, shapes());
    if (!g_state.detailShape)
        g_state.detailShape = load(device, details());
    if (!g_state.front)
        device->CreateTexture(kFront, 1, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_state.front, 0);
    if (!g_state.shape || !g_state.detailShape || !g_state.front)
    {
        g_state.lacks = true;
        return false;
    }
    if (detail != g_state.asked)
    {
        releasePictures();
        g_state.asked = g_state.detail = detail;
    }
    if (g_state.detail != Flat && (!allocate(device, g_state.halves[Above], kSizes[detail].side)
                                   || (flies && !allocate(device, g_state.halves[Below], kSizes[detail].side))))
    {
        releasePictures();
        g_state.detail = Flat;                              // until something else is asked for, or the device is reset
    }
    if (!flies)
    {
        g_state.halves[Below].any = false;                  // it begins again the next time
        g_state.halves[Below].part = 0;
    }
    g_state.shadeSide = shade && g_state.groundSurface ? kShadeSides[g_state.detail] : 0;
    return true;
}

bool groundReady(IDirect3DDevice9* device, const weather::Land* land)
{
    Ground& ground = g_state.ground;
    ground.shade[2] = 0.0f;                 // until the clouds of this picture are drawn
    if (g_state.lacks)
        return false;
    if (!ground.texture
        && (FAILED(device->CreateTexture(kGroundSide, kGroundSide, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &ground.texture, 0))
            || FAILED(ground.texture->GetSurfaceLevel(0, &g_state.groundSurface))))
    {
        releaseCom(g_state.groundSurface);
        releaseCom(ground.texture);
        g_state.lacks = true;
        return false;
    }
    if (!land || !land->ready())
        ground.land = 0.0f;
    else if (ground.land <= 0.0f || g_state.landNumber != land->number())
    {
        g_state.landNumber = land->number();
        ground.land = showLand(device, *land) ? static_cast<float>(weather::kLandSide) / kGroundSide / (2.0f * land->half()) : 0.0f;
    }
    return true;
}

const Ground& ground() { return g_state.ground; }
IDirect3DSurface9* groundSurface() { return g_state.groundSurface; }
bool shaped() { return g_state.shape != 0; }

void advance(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, float ground, bool again)
{
    fillFront(field);
    canvas.begin();
    if (g_state.shadeSide)
        drawShade(canvas, field, eye, sun, ground);
    const auto apart = [&](const Vec3& from) {
        const float x = eye.x - from.x, y = eye.y - from.y, z = eye.z - from.z;
        return std::sqrt(x * x + y * y + z * z);
    };
    // Somewhere else all at once; not a jet, which gets as far while a picture is made and shown.
    const bool leapt = g_state.eyeKnown && apart(g_state.eye) > kJump;
    g_state.eye = eye;
    g_state.eyeKnown = true;
    if (g_state.detail != Flat)
        for (int i = 0; i < SideCount; ++i)
        {
            const Half& half = g_state.halves[i];
            const Side side = static_cast<Side>(i);
            const bool jumped = again || (half.any && (leapt || apart(half.pictures[half.newer].eye) > kLost));
            if (side == Above)
                advanceHalf(canvas, field, eye, sun, side, jumped || !half.any);
            else if (half.pictures[0].texture && eye.y > field.base - kNearClouds)
                // Who comes from below sees none of it yet: there is time to make the first one bit by bit.
                advanceHalf(canvas, field, eye, sun, side, jumped);
        }
    canvas.end();
}

namespace {

float share(float value) { return std::max(0.0f, std::min(1.0f, value)); }

// Metres up or down to the clouds, for the way that they move.
float awayTo(Side side, const Field& field, const Vec3& eye)
{
    return std::max(50.0f, side == Above ? field.base + 0.25f * field.thickness - eye.y : eye.y - field.base - kTops * field.thickness);
}

// The two pictures of a half, and where in them one looks: how far the eye and the clouds have come since each.
void show(ID3DXEffect* effect, Side side, const Field& field, const Vec3& eye, const char* older, const char* newer, const char* shifts)
{
    const Half& half = g_state.halves[side];
    D3DXVECTOR4 shift[2] = { D3DXVECTOR4(0.0f, 0.0f, 0.0f, awayTo(side, field, eye)), D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f) };
    if (g_state.detail != Flat)
    {
        shift[1].w = static_cast<float>(half.part) / kSizes[g_state.detail].parts;
        for (int i = 0; i < 2; ++i)
        {
            const Picture& picture = half.pictures[i ? half.newer : half.older];
            shift[i].x = eye.x - picture.eye.x + field.drift[0] - picture.drift[0];
            shift[i].y = eye.y - picture.eye.y;
            shift[i].z = eye.z - picture.eye.z + field.drift[2] - picture.drift[2];
            effect->SetTexture(i ? newer : older, picture.texture);
        }
    }
    effect->SetVectorArray(shifts, shift, 2);
}

// `there`: how much of them there is for the sheet.
void drawHalf(Canvas& canvas, const char* const techniques[2], Side side, const Field& field, const Vec3& eye, const Vec3& sun, const float right[3],
              const float up[3], const float forward[3], const Colours& colours, const Flash* flashes, int count, int width, int height, float there)
{
    ID3DXEffect* const effect = canvas.effect();
    const Half& half = g_state.halves[side];
    const bool volume = g_state.detail != Flat;
    if (volume && !half.any)
        return;
    giveField(effect, field, eye, sun, 0);
    give(effect, "CloudTexel", 1.0f / width, 1.0f / height, 0.0f, 0.0f);
    const D3DXVECTOR4 rays[3] = { D3DXVECTOR4(right[0], right[1], right[2], 0.0f), D3DXVECTOR4(up[0], up[1], up[2], 0.0f),
                                  D3DXVECTOR4(forward[0], forward[1], forward[2], 0.0f) };
    effect->SetVectorArray("WeatherRays", rays, 3);
    show(effect, side, field, eye, "CloudOlder", "CloudNewer", "CloudShift");
    // Who is among the clouds sees both halves, and nothing of where they meet.
    const Side other = side == Above ? Below : Above;
    const bool meet = volume && g_state.halves[other].any && eye.y > field.base;
    if (meet)
        show(effect, other, field, eye, "CloudOtherOlder", "CloudOtherNewer", "CloudOther");
    give(effect, "CloudMeet", meet ? share((eye.y - field.base) / 20.0f) : 0.0f, 0.0f, 0.0f, 0.0f);
    give(effect, "CloudSunLight", colours.sunLight[0], colours.sunLight[1], colours.sunLight[2],
         static_cast<float>(std::max(1, kSizes[g_state.detail].side)));
    give(effect, "CloudSkyLight", colours.skyLight[0], colours.skyLight[1], colours.skyLight[2], there);
    // The sky of the map shows through that of the weather, and ends in the colour of its fog: together they are what the ground fades into.
    const float* const haze = side == Above ? colours.air : colours.haze;
    give(effect, "CloudHaze", haze[0], haze[1], haze[2], colours.hazeShare);
    give(effect, "CloudHazeUp", colours.hazeUp, colours.glow[0], colours.glow[1], colours.glow[2]);
    // Down among them one sees nothing that is far away.
    const float high = share((eye.y - field.base) / (0.3f * field.thickness) - 2.0f);
    float rest[3];
    restOf(field, colours, rest);
    give(effect, "CloudFar", high * rest[0], high * rest[1], high * rest[2], volume ? field.air[2] * awayTo(Below, field, eye) : 0.0f);
    give(effect, "CloudHazeBend", 1.0f + 0.6f * std::min(1.0f, 2.0f * colours.hazeUp), 0.0f, 0.0f, 0.0f);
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
    canvas.square(techniques[volume]);
}

} // namespace

void drawSky(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, const float right[3], const float up[3],
             const float forward[3], const Colours& colours, const Flash* flashes, int count, int width, int height)
{
    static const char* const kTechniques[2] = { "CloudSheet", "CloudSky" };
    give(canvas.effect(), "CloudFloor", 0.0f, 0.0f, 0.0f, 1.0f - share((eye.y - field.base) / kAmong));
    drawHalf(canvas, kTechniques, Above, field, eye, sun, right, up, forward, colours, flashes, count, width, height,
             1.0f - share((eye.y - field.base) / field.thickness));
}

void drawBelow(Canvas& canvas, const Field& field, const Vec3& eye, const Vec3& sun, const float right[3], const float up[3],
               const float forward[3], const Colours& colours, const Flash* flashes, int count, int width, int height, const float depth[2])
{
    static const char* const kTechniques[2] = { "CloudSheetBelow", "CloudsBelow" };
    const float over = share((eye.y - field.base) / field.thickness);
    if (over <= 0.0f)
        return;
    // In volume they have the air before them already, each as far away as it is, and only what is open is closed by it.
    give(canvas.effect(), "CloudFloor", awayTo(Below, field, eye), depth[0], depth[1], share(g_state.detail != Flat ? (eye.y - field.base - kTops * field.thickness) / kAmong : 2.5f * over));
    drawHalf(canvas, kTechniques, Below, field, eye, sun, right, up, forward, colours, flashes, count, width, height, share(2.5f * over));
}

} // namespace clouds
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
