// [CHOSEN, not recovered] See HudWarp.h.
#include "HudWarp.h"
#if !DEDICATED

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const float kStrip = 8.0f;                      // units high, of a disturbed picture
const float kBand = 24.0f;                      // of the bright band that runs down

// 0 to 1, the same for the same two numbers.
double chance(int a, int b)
{
    std::uint32_t value = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u + 2246822519u;
    value = (value ^ (value >> 13)) * 1274126177u;
    return static_cast<double>((value ^ (value >> 16)) & 0xFFFFFFu) / 16777216.0;
}

void move(meme::Quad& quad, meme::Rect& clip, float x, float y)
{
    for (meme::QuadCorner& corner : quad.corners)
    {
        corner.x += x;
        corner.y += y;
    }
    if (quad.clip)
    {
        clip = *quad.clip;
        clip.x += x;
        clip.y += y;
        quad.clip = &clip;
    }
}

void fade(meme::Quad& quad, double by)
{
    for (meme::QuadCorner& corner : quad.corners)
        corner.color.a *= static_cast<float>(by);
}

void light(meme::Quad& quad, float red, float green, float blue, double by)      // is added to what is there
{
    quad.state0c = 2;
    for (meme::QuadCorner& corner : quad.corners)
    {
        corner.color.r *= red;
        corner.color.g *= green;
        corner.color.b *= blue;
        corner.color.a *= static_cast<float>(by);
    }
}

// Only what lies between two heights. False: nothing of it does.
bool between(meme::Quad& quad, meme::Rect& clip, float top, float foot)
{
    float left = quad.corners[0].x, right = left, high = quad.corners[0].y, low = high;
    for (const meme::QuadCorner& corner : quad.corners)
    {
        left = std::min(left, corner.x);
        right = std::max(right, corner.x);
        high = std::min(high, corner.y);
        low = std::max(low, corner.y);
    }
    if (quad.clip)
    {
        left = std::max(left, quad.clip->x);
        right = std::min(right, quad.clip->x + quad.clip->width);
        high = std::max(high, quad.clip->y);
        low = std::min(low, quad.clip->y + quad.clip->height);
    }
    high = std::max(high, top);
    low = std::min(low, foot);
    if (low <= high || right <= left)
        return false;
    clip.x = left;
    clip.y = high;
    clip.width = right - left;
    clip.height = low - high;
    clip.z = 0.0f;
    quad.clip = &clip;
    return true;
}

} // anonymous namespace

namespace { const char* const kNames[] = { "glitch", "scan", "ghost", "curve", "blur" }; }

std::string warpNames()
{
    std::string out;
    for (int i = 0; i < static_cast<int>(Warp::Count); ++i)
        out += std::string(i ? ", " : "") + kNames[i];
    return out;
}

bool warpNamed(const std::string& name, Warp& out)
{
    for (int i = 0; i < static_cast<int>(Warp::Count); ++i)
    {
        bool same = std::string(kNames[i]).size() == name.size();
        for (size_t k = 0; same && k < name.size(); ++k)
            same = (name[k] | 32) == kNames[i][k];
        if (same)
            return out = static_cast<Warp>(i), true;
    }
    return false;
}

bool Warps::any() const
{
    for (const double one : strong)
        if (one > 0.001)
            return true;
    return false;
}

void Warps::draw(const meme::Quad& given, bool pieces, const std::function<void(meme::Quad&)>& onto) const
{
    const auto how = [&](Warp warp) { return std::max(0.0, std::min(1.0, strong[static_cast<int>(warp)])); };
    const double glitch = how(Warp::Glitch), scan = how(Warp::Scan), ghost = how(Warp::Ghost), curve = how(Warp::Curve), blur = how(Warp::Blur);

    // From the last step to the first: each hands on what the next one draws.
    const auto last = [&](meme::Quad& quad) {
        onto(quad);
        if (scan > 0.001)
        {
            meme::Quad  bright = quad;
            meme::Rect  clip;
            const float top = static_cast<float>(-300.0 + std::fmod(now * 170.0, 600.0 + kBand)) - kBand;
            if (!quad.texture2 && between(bright, clip, top, top + kBand))
            {
                light(bright, 1.0f, 1.0f, 1.0f, 0.55 * scan);
                onto(bright);
            }
        }
    };
    const auto torn = [&](meme::Quad& quad) {
        if (glitch <= 0.001)
            return last(quad);
        const int beat = static_cast<int>(std::floor(std::fmod(now, 3600.0) * 13.0));
        fade(quad, 1.0 - 0.45 * glitch * chance(beat, 977));
        const auto off = [&](int strip) { return chance(strip, beat) < 0.42 * glitch ? static_cast<float>((chance(strip, beat + 5000) - 0.5) * 52.0 * glitch) : 0.0f; };
        float high = quad.corners[0].y, low = high;
        for (const meme::QuadCorner& corner : quad.corners)
        {
            high = std::min(high, corner.y);
            low = std::max(low, corner.y);
        }
        const int first = static_cast<int>(std::floor(high / kStrip)), end = static_cast<int>(std::floor(low / kStrip));
        meme::Rect clip, moved;
        if (quad.texture2 || end - first > 200)               // a second picture lies over its clip: it goes as a whole
        {
            move(quad, moved, off((first + end) / 2), 0.0f);
            return last(quad);
        }
        for (int strip = first; strip <= end;)
        {
            const float by = off(strip);
            int         next = strip + 1;
            while (next <= end && off(next) == by)
                ++next;
            meme::Quad part = quad;
            if ((strip == first && next > end) || between(part, clip, strip * kStrip, next * kStrip))
            {
                if (by != 0.0f)
                {
                    meme::Quad red = part, blue = part;
                    move(red, moved, by * 1.5f, 0.0f);
                    light(red, 1.0f, 0.15f, 0.15f, 0.6);
                    onto(red);
                    move(blue, moved, by * 0.5f, 0.0f);
                    light(blue, 0.15f, 0.4f, 1.0f, 0.6);
                    onto(blue);
                    move(part, moved, by, 0.0f);
                }
                last(part);
            }
            strip = next;
        }
    };
    const auto twice = [&](meme::Quad& quad) {
        meme::Rect clip;
        if (ghost > 0.001)
            for (int side = 1; side <= 2; ++side)
            {
                meme::Quad  copy = quad;
                const float sway = static_cast<float>(std::sin(now * (side == 1 ? 1.7 : 2.3)) * 1.2);
                move(copy, clip, static_cast<float>(ghost) * (side == 1 ? 5.0f + sway : -3.0f + sway), static_cast<float>(ghost) * side * 0.8f);
                light(copy, side == 1 ? 0.5f : 1.0f, 0.8f, side == 1 ? 1.0f : 0.6f, 0.34 * ghost);
                onto(copy);
            }
        if (blur <= 0.001)
            return torn(quad);
        for (int i = 0; i < 6; ++i)
        {
            meme::Quad   copy = quad;
            const double turn = i * 1.0471975512;
            move(copy, clip, static_cast<float>(std::cos(turn) * 3.6 * blur), static_cast<float>(std::sin(turn) * 3.6 * blur));
            fade(copy, 0.24 * blur);
            onto(copy);
        }
        fade(quad, 1.0 - 0.62 * blur);
        torn(quad);
    };

    meme::Quad quad = given;
    if (curve <= 0.001)
        return twice(quad);
    // As on the glass of an old screen: the farther from its middle, the closer to it.
    const auto bent = [&](meme::QuadCorner& corner) {
        const double x = corner.x / half, y = corner.y / 300.0, in = 1.0 - 0.085 * curve * (x * x + y * y);
        corner.x = static_cast<float>(corner.x * in);
        corner.y = static_cast<float>(corner.y * in);
    };
    const double wide = std::hypot(quad.corners[1].x - quad.corners[0].x, quad.corners[1].y - quad.corners[0].y), high = std::hypot(quad.corners[3].x - quad.corners[0].x, quad.corners[3].y - quad.corners[0].y);
    const int across = pieces && !quad.clip ? std::max(1, std::min(12, static_cast<int>(std::ceil(wide / 48.0)))) : 1, down = pieces && !quad.clip ? std::max(1, std::min(12, static_cast<int>(std::ceil(high / 48.0)))) : 1;
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x)
        {
            meme::Quad  part = given;
            const float a[4] = { static_cast<float>(x) / across, static_cast<float>(x + 1) / across, static_cast<float>(x + 1) / across, static_cast<float>(x) / across };
            const float b[4] = { static_cast<float>(y) / down, static_cast<float>(y) / down, static_cast<float>(y + 1) / down, static_cast<float>(y + 1) / down };
            for (int i = 0; i < 4; ++i)
            {
                const auto at = [&](float meme::QuadCorner::*of) {
                    const float top = given.corners[0].*of + (given.corners[1].*of - given.corners[0].*of) * a[i], foot = given.corners[3].*of + (given.corners[2].*of - given.corners[3].*of) * a[i];
                    return top + (foot - top) * b[i];
                };
                const auto tone = [&](float meme::Color::*of) {
                    const float top = given.corners[0].color.*of + (given.corners[1].color.*of - given.corners[0].color.*of) * a[i];
                    const float foot = given.corners[3].color.*of + (given.corners[2].color.*of - given.corners[3].color.*of) * a[i];
                    return top + (foot - top) * b[i];
                };
                meme::QuadCorner& corner = part.corners[i];
                corner.x = at(&meme::QuadCorner::x);
                corner.y = at(&meme::QuadCorner::y);
                corner.z = given.corners[0].z;
                corner.color = meme::Color{ tone(&meme::Color::r), tone(&meme::Color::g), tone(&meme::Color::b), tone(&meme::Color::a) };
                bent(corner);
            }
            if (across > 1 || down > 1)
                showPiece(part, a[0], b[0], a[1], b[2]);
            twice(part);
        }
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
