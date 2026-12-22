// [CHOSEN, not recovered] docs/weather.md
#ifdef BF2_IMAGE_RENDDX9

#include "TrackPictures.h"

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace tracks {

namespace {

const int   kBlocks = 16;               // steps in which the picture follows the camera, of its width
const float kBeyond = 1.5f;             // of a track, to each side: where its rim is
const float kStep = 0.93f;              // what is left of the tracks when the snow has filled them once more
const int   kBatch = 1024;              // tracks

struct Size { int side; float metres; };
const Size kSizes[DetailCount] = { { 0, 0.0f }, { 1024, 51.2f }, { 2048, 81.92f }, { 4096, 163.84f } };

struct State
{
    State() : detail(None), lacks(false), texture(0), surface(0), known(false), done(0), level(0), filled(0.0) { middle[0] = middle[1] = 0.0f; }

    Detail   detail;
    bool     lacks;                     // there is no room for it, until another is asked for or the device is reset
    IDirect3DTexture9* texture;
    IDirect3DSurface9* surface;
    bool     known;                     // what it shows is of `middle`, `done` and `level`
    float    middle[2];
    unsigned done, level;               // tracks that are in it; of which level
    double   filled;                    // weather::Tracks::fallen when it was last filled
} g_state;

struct Rect { float left, low, right, high; };              // metres

template <typename T> void releaseCom(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

void corners(std::vector<Corner>& all, const weather::Track& track, const Size& size, const float origin[2], float left)
{
    static const float kAcross[6] = { -1, 1, -1, -1, 1, 1 }, kAlong[6] = { -1, -1, 1, 1, -1, 1 };
    const float length = std::max(0.01f, std::sqrt(track.alongX * track.alongX + track.alongZ * track.alongZ));
    const float x = track.alongX / length, z = track.alongZ / length;
    // A wheel's pieces lie end to end: their rims are at their sides alone.
    const bool ribbon = track.shape == weather::Tyre || track.shape == weather::Chain;
    const float beyond = ribbon ? 1.0f + 0.04f / length : kBeyond;
    for (int k = 0; k < 6; ++k)
    {
        const float aside = kAcross[k] * kBeyond * track.across, ahead = kAlong[k] * beyond * length;
        Corner one;
        // Half a texel: a pixel of the target is drawn at its corner, and read at its middle.
        one.place[0] = ((track.x + x * ahead + z * aside - origin[0]) / size.metres) * 2.0f - 1.0f - 1.0f / size.side;
        one.place[1] = 1.0f - ((track.z + z * ahead - x * aside - origin[1]) / size.metres) * 2.0f + 1.0f / size.side;
        one.place[2] = 0.0f;
        one.across = kAcross[k] * kBeyond;
        one.along = kAlong[k] * beyond;
        one.shape = static_cast<float>(track.shape);
        one.way = track.way;
        one.width = track.across;
        one.length = length;
        one.deep = track.deep * left;
        one.seed = std::fabs(std::fmod(track.x * 3.7f + track.z * 5.3f, 17.0f));
        all.push_back(one);
    }
}

// Draws the tracks [first, last) into a part of the ground that lies within the picture, empty before when `anew`.
void draw(Canvas& canvas, const weather::Tracks& made, const Rect& part, unsigned first, unsigned last, bool anew)
{
    static std::vector<Corner> all;
    const Size& size = kSizes[g_state.detail];
    const float metres = size.metres, texel = metres / size.side;
    // The picture goes on at its edges: each of its copies on the ground that the part touches, by itself.
    for (int tz = static_cast<int>(std::floor(part.low / metres)); tz * metres < part.high - 0.5f * texel; ++tz)
        for (int tx = static_cast<int>(std::floor(part.left / metres)); tx * metres < part.right - 0.5f * texel; ++tx)
        {
            const float origin[2] = { tx * metres, tz * metres };
            const Rect here = { std::max(part.left, origin[0]), std::max(part.low, origin[1]), std::min(part.right, origin[0] + metres),
                                std::min(part.high, origin[1] + metres) };
            const RECT pixels = { static_cast<LONG>((here.left - origin[0]) / texel + 0.5f), static_cast<LONG>((here.low - origin[1]) / texel + 0.5f),
                                  static_cast<LONG>((here.right - origin[0]) / texel + 0.5f), static_cast<LONG>((here.high - origin[1]) / texel + 0.5f) };
            if (pixels.left >= pixels.right || pixels.top >= pixels.bottom)
                continue;
            canvas.device()->SetScissorRect(&pixels);
            if (anew)
            {
                const D3DRECT area = { pixels.left, pixels.top, pixels.right, pixels.bottom };
                canvas.device()->Clear(1, &area, D3DCLEAR_TARGET, 0, 1.0f, 0);
            }
            all.clear();
            for (unsigned i = first; i != last; ++i)
            {
                const weather::Track& track = made.ring[i % weather::Tracks::kMost];
                const float reach = kBeyond * (std::fabs(track.alongX) + std::fabs(track.alongZ) + track.across);
                if (track.x + reach < here.left || track.x - reach > here.right || track.z + reach < here.low || track.z - reach > here.high)
                    continue;
                const float left = weather::leftOf(track, made.fallen);
                if (left < 0.02f)
                    continue;
                corners(all, track, size, origin, left);
                if (all.size() >= 6 * kBatch)
                {
                    canvas.triangles("WeatherTrack", &all[0], static_cast<int>(all.size()), 1.0f);
                    all.clear();
                }
            }
            if (!all.empty())
                canvas.triangles("WeatherTrack", &all[0], static_cast<int>(all.size()), 1.0f);
        }
}

void fill(Canvas& canvas, float share)
{
    static const float kX[6] = { -1, 1, -1, -1, 1, 1 }, kY[6] = { 1, 1, -1, -1, 1, -1 };
    Corner all[6] = {};
    for (int k = 0; k < 6; ++k)
    {
        all[k].place[0] = kX[k] * 1.01f;
        all[k].place[1] = kY[k] * 1.01f;
    }
    const RECT whole = { 0, 0, kSizes[g_state.detail].side, kSizes[g_state.detail].side };
    canvas.device()->SetScissorRect(&whole);
    canvas.triangles("WeatherTrackFill", all, 6, share);
}

} // namespace

void release()
{
    releaseCom(g_state.surface);
    releaseCom(g_state.texture);
    g_state = State();
}

void forget() { g_state.known = false; }

bool advance(Canvas& canvas, Detail detail, const weather::Tracks& made, const Vec3& eye)
{
    if (detail != g_state.detail)
        release();
    g_state.detail = detail;
    if (detail == None)
        return true;
    if (g_state.lacks)
        return false;
    const Size& size = kSizes[detail];
    if (!g_state.texture
        && (FAILED(canvas.device()->CreateTexture(size.side, size.side, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_state.texture, 0))
            || FAILED(g_state.texture->GetSurfaceLevel(0, &g_state.surface))))
    {
        release();
        g_state.detail = detail;
        g_state.lacks = true;
        return false;
    }

    const float block = size.metres / kBlocks, half = 0.5f * size.metres;
    const float x = std::floor(eye.x / block + 0.5f) * block, z = std::floor(eye.z / block + 0.5f) * block;
    const float goneX = x - g_state.middle[0], goneZ = z - g_state.middle[1];
    const bool anew = !g_state.known || g_state.level != made.level || made.count - g_state.done > weather::Tracks::kMost / 2
                   || std::fabs(goneX) > half || std::fabs(goneZ) > half;
    const double since = made.fallen - g_state.filled;
    const float share = static_cast<float>(std::exp(-since));
    const bool moves = std::fabs(goneX) > 0.5f * block || std::fabs(goneZ) > 0.5f * block;
    if (!anew && !moves && made.count == g_state.done && share > kStep)
        return true;

    // What the ring still holds.
    const unsigned first = made.count > weather::Tracks::kMost ? made.count - weather::Tracks::kMost : 0;
    const Rect whole = { x - half, z - half, x + half, z + half };
    canvas.begin(g_state.surface);
    if (anew)
    {
        g_state.filled = made.fallen;
        draw(canvas, made, whole, first, made.count, true);
    }
    else
    {
        if (share <= kStep)
        {
            g_state.filled = made.fallen;
            fill(canvas, share);
        }
        // The strips that the picture comes to, then what is new in all of it.
        if (std::fabs(goneX) > 0.5f * block)
        {
            const Rect strip = { goneX > 0.0f ? whole.right - goneX : whole.left, whole.low, goneX > 0.0f ? whole.right : whole.left - goneX, whole.high };
            draw(canvas, made, strip, first, made.count, true);
        }
        if (std::fabs(goneZ) > 0.5f * block)
        {
            const Rect strip = { whole.left, goneZ > 0.0f ? whole.high - goneZ : whole.low, whole.right, goneZ > 0.0f ? whole.high : whole.low - goneZ };
            draw(canvas, made, strip, first, made.count, true);
        }
        if (made.count != g_state.done)
            draw(canvas, made, whole, std::max(first, g_state.done), made.count, false);
    }
    canvas.end();
    g_state.middle[0] = x;
    g_state.middle[1] = z;
    g_state.done = made.count;
    g_state.level = made.level;
    g_state.known = true;
    return true;
}

IDirect3DTexture9* texture() { return g_state.known ? g_state.texture : 0; }

void place(float out[4])
{
    const Size& size = kSizes[g_state.detail];
    out[0] = g_state.known ? 1.0f / size.metres : 0.0f;
    out[1] = g_state.middle[0];
    out[2] = g_state.middle[1];
    out[3] = g_state.known ? 0.5f * size.metres - 2.0f * size.metres / size.side : 0.0f;
}

} // namespace tracks
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
