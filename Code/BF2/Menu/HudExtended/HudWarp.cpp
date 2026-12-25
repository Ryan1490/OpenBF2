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
const float kCell = 20.0f;                      // of the squares that are lost or go astray
const float kLine = 3.0f;                       // from one line of an old screen to the next
const int   kMostCells = 900;                   // of one quad: what is larger is left whole

const char* const kNames[] = { "glitch", "scan", "ghost", "curve", "blur", "blocks", "lost", "roll", "split", "grey", "lines", "snow", "freeze" };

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

} // anonymous namespace

double chance(int a, int b)
{
    std::uint32_t value = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u + 2246822519u;
    value = (value ^ (value >> 13)) * 1274126177u;
    return static_cast<double>((value ^ (value >> 16)) & 0xFFFFFFu) / 16777216.0;
}

void placeOf(const meme::Quad& quad, float& left, float& top, float& right, float& foot)
{
    left = right = quad.corners[0].x;
    top = foot = quad.corners[0].y;
    for (const meme::QuadCorner& corner : quad.corners)
    {
        left = std::min(left, corner.x);
        right = std::max(right, corner.x);
        top = std::min(top, corner.y);
        foot = std::max(foot, corner.y);
    }
    if (quad.clip)
    {
        left = std::max(left, quad.clip->x);
        right = std::min(right, quad.clip->x + quad.clip->width);
        top = std::max(top, quad.clip->y);
        foot = std::min(foot, quad.clip->y + quad.clip->height);
    }
}

bool cutTo(meme::Quad& quad, meme::Rect& clip, float left, float top, float right, float foot)
{
    float ownLeft, ownTop, ownRight, ownFoot;
    placeOf(quad, ownLeft, ownTop, ownRight, ownFoot);
    left = std::max(left, ownLeft);
    top = std::max(top, ownTop);
    right = std::min(right, ownRight);
    foot = std::min(foot, ownFoot);
    if (foot <= top || right <= left)
        return false;
    clip.x = left;
    clip.y = top;
    clip.width = right - left;
    clip.height = foot - top;
    clip.z = 0.0f;
    quad.clip = &clip;
    return true;
}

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
    for (int i = 0; i < static_cast<int>(Warp::Snow); ++i)
        if (strong[i] > 0.001)
            return true;
    return false;
}

void Warps::draw(const meme::Quad& given, bool pieces, const std::function<void(meme::Quad&)>& onto) const
{
    const auto how = [&](Warp warp) { return std::max(0.0, std::min(1.0, strong[static_cast<int>(warp)])); };
    const double glitch = how(Warp::Glitch), scan = how(Warp::Scan), ghost = how(Warp::Ghost), curve = how(Warp::Curve), blur = how(Warp::Blur), blocks = how(Warp::Blocks),
                 lost = how(Warp::Lost), roll = how(Warp::Roll), split = how(Warp::Split), grey = how(Warp::Grey), lines = how(Warp::Lines);
    const double clock = std::fmod(now, 3600.0);

    // From the last step to the first: each hands on what the next one draws.
    const auto band = [&](meme::Quad& quad) {
        onto(quad);
        if (scan > 0.001)
        {
            meme::Quad  bright = quad;
            meme::Rect  clip;
            const float at = static_cast<float>(-300.0 + std::fmod(now * 170.0, 600.0 + kBand)) - kBand;
            if (!quad.texture2 && cutTo(bright, clip, -1.0e6f, at, 1.0e6f, at + kBand))
            {
                light(bright, 1.0f, 1.0f, 1.0f, 0.55 * scan);
                onto(bright);
            }
        }
    };
    const auto last = [&](meme::Quad& quad) {
        if (lines <= 0.001 || quad.texture2)
            return band(quad);
        // Two of three parts of each line as they are, the third darker: all of them the same on every quad.
        float left, high, right, low;
        placeOf(quad, left, high, right, low);
        const int first = static_cast<int>(std::floor(high / kLine)), end = static_cast<int>(std::floor(low / kLine));
        if (end - first > 260)
            return band(quad);
        for (int line = first; line <= end; ++line)
            for (int half_ = 0; half_ < 2; ++half_)
            {
                meme::Quad  part = quad;
                meme::Rect  clip;
                const float at = line * kLine + (half_ ? kLine * 0.62f : 0.0f), to = half_ ? (line + 1) * kLine : at + kLine * 0.62f;
                if (!cutTo(part, clip, -1.0e6f, at, 1.0e6f, to))
                    continue;
                if (half_)
                    fade(part, 1.0 - 0.75 * lines);
                band(part);
            }
    };
    const auto rolled = [&](meme::Quad& quad) {
        const double high = std::max(1.0f, foot - top) * 1.12;                  // with the black bar between two pictures
        const double by = roll > 0.001 ? std::fmod(clock * (120.0 + 420.0 * roll), high) : 0.0;
        if (by <= 0.0 || quad.texture2)
            return last(quad);
        for (int again = 0; again < 2; ++again)
        {
            meme::Quad copy = quad;
            meme::Rect moved, clip;
            const double down = again ? by - high : by;
            move(copy, moved, static_cast<float>(roll * 9.0 * std::sin((copy.corners[0].y + down) * 0.05 + clock * 14.0)), static_cast<float>(down));
            if (cutTo(copy, clip, -1.0e6f, top, 1.0e6f, foot))
                last(copy);
        }
    };
    const auto torn = [&](meme::Quad& quad) {
        if (glitch <= 0.001)
            return rolled(quad);
        const int beat = static_cast<int>(std::floor(clock * 13.0));
        fade(quad, 1.0 - 0.45 * glitch * chance(beat, 977));
        const auto off = [&](int strip) { return chance(strip, beat) < 0.42 * glitch ? static_cast<float>((chance(strip, beat + 5000) - 0.5) * 52.0 * glitch) : 0.0f; };
        float left, high, right, low;
        placeOf(quad, left, high, right, low);
        const int first = static_cast<int>(std::floor(high / kStrip)), end = static_cast<int>(std::floor(low / kStrip));
        meme::Rect clip, moved;
        if (quad.texture2 || end - first > 200)               // a second picture lies over its clip: it goes as a whole
        {
            move(quad, moved, off((first + end) / 2), 0.0f);
            return rolled(quad);
        }
        for (int strip = first; strip <= end;)
        {
            const float by = off(strip);
            int         next = strip + 1;
            while (next <= end && off(next) == by)
                ++next;
            meme::Quad part = quad;
            if ((strip == first && next > end) || cutTo(part, clip, -1.0e6f, strip * kStrip, 1.0e6f, next * kStrip))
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
                rolled(part);
            }
            strip = next;
        }
    };
    const auto squares = [&](meme::Quad& quad) {
        if (blocks <= 0.001 && lost <= 0.001)
            return torn(quad);
        const int beat = static_cast<int>(std::floor(clock * 8.0)), slow = static_cast<int>(std::floor(clock * 5.0));
        const auto gone = [&](int x, int y) { return lost > 0.001 && chance(x * 13 + y * 101, slow) < 0.78 * lost; };
        const auto astray = [&](int x, int y) { return blocks > 0.001 && chance(x * 91 + y * 17, beat + 9000) < 0.34 * blocks; };
        float left, high, right, low;
        placeOf(quad, left, high, right, low);
        const int x0 = static_cast<int>(std::floor(left / kCell)), x1 = static_cast<int>(std::floor(right / kCell)), y0 = static_cast<int>(std::floor(high / kCell)),
                  y1 = static_cast<int>(std::floor(low / kCell));
        if (quad.texture2 || (x1 - x0 + 1) * (y1 - y0 + 1) > kMostCells)
        {
            if (!gone((x0 + x1) / 2, (y0 + y1) / 2))
                torn(quad);
            return;
        }
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1;)
            {
                if (gone(x, y))
                {
                    ++x;
                    continue;
                }
                const bool off = astray(x, y);
                int        next = x + 1;
                while (!off && next <= x1 && !gone(next, y) && !astray(next, y))    // all that stay side by side: one piece
                    ++next;
                meme::Quad part = quad;
                meme::Rect clip, moved;
                if (cutTo(part, clip, x * kCell, y * kCell, next * kCell, (y + 1) * kCell))
                {
                    if (off)
                        move(part, moved, static_cast<float>(std::floor((chance(x + y * 53, beat) - 0.5) * 6.0 + 0.5)) * kCell, static_cast<float>(std::floor((chance(x * 3 + y, beat + 77) - 0.5) * 3.0 + 0.5)) * kCell);
                    torn(part);
                }
                x = next;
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
        if (split > 0.001)
        {
            const float by = static_cast<float>(split * 9.0 * (0.7 + 0.3 * std::sin(clock * 9.0)));
            for (int side = 0; side < 2; ++side)
            {
                meme::Quad copy = quad;
                move(copy, clip, side ? by : -by, 0.0f);
                light(copy, side ? 0.1f : 1.0f, side ? 0.35f : 0.12f, side ? 1.0f : 0.1f, 0.8 * std::min(1.0, split * 3.0));
                onto(copy);
            }
            for (meme::QuadCorner& corner : quad.corners)                       // what is left where it was
            {
                corner.color.r *= static_cast<float>(1.0 - 0.7 * std::min(1.0, split * 3.0));
                corner.color.b *= static_cast<float>(1.0 - 0.6 * std::min(1.0, split * 3.0));
            }
        }
        if (blur <= 0.001)
            return squares(quad);
        for (int i = 0; i < 6; ++i)
        {
            meme::Quad   copy = quad;
            const double turn = i * 1.0471975512;
            move(copy, clip, static_cast<float>(std::cos(turn) * 3.6 * blur), static_cast<float>(std::sin(turn) * 3.6 * blur));
            fade(copy, 0.24 * blur);
            onto(copy);
        }
        fade(quad, 1.0 - 0.62 * blur);
        squares(quad);
    };

    meme::Quad quad = given;
    if (grey > 0.001)
        for (meme::QuadCorner& corner : quad.corners)
        {
            const float same = 0.3f * corner.color.r + 0.59f * corner.color.g + 0.11f * corner.color.b, part = static_cast<float>(grey);
            corner.color.r += (same - corner.color.r) * part;
            corner.color.g += (same - corner.color.g) * part;
            corner.color.b += (same - corner.color.b) * part;
        }
    if (curve <= 0.001)
        return twice(quad);
    // As on the glass of an old screen: the farther from its middle, the closer to it.
    const auto bent = [&](meme::QuadCorner& corner) {
        const double x = corner.x / half, y = corner.y / 300.0, in = 1.0 - 0.085 * curve * (x * x + y * y);
        corner.x = static_cast<float>(corner.x * in);
        corner.y = static_cast<float>(corner.y * in);
    };
    const meme::Quad flat = quad;
    const double     wide = std::hypot(quad.corners[1].x - quad.corners[0].x, quad.corners[1].y - quad.corners[0].y), high = std::hypot(quad.corners[3].x - quad.corners[0].x, quad.corners[3].y - quad.corners[0].y);
    const int        across = pieces && !quad.clip ? std::max(1, std::min(12, static_cast<int>(std::ceil(wide / 48.0)))) : 1, down = pieces && !quad.clip ? std::max(1, std::min(12, static_cast<int>(std::ceil(high / 48.0)))) : 1;
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x)
        {
            meme::Quad part = flat;
            if (across > 1 || down > 1)
                pieceOfQuad(part, flat, static_cast<float>(x) / across, static_cast<float>(y) / down, static_cast<float>(x + 1) / across, static_cast<float>(y + 1) / down);
            for (meme::QuadCorner& corner : part.corners)
                bent(corner);
            twice(part);
        }
}

void pieceOfQuad(meme::Quad& part, const meme::Quad& whole, float left, float top, float right, float foot)
{
    const float a[4] = { left, right, right, left }, b[4] = { top, top, foot, foot };
    for (int i = 0; i < 4; ++i)
    {
        const auto at = [&](float meme::QuadCorner::*of) {
            const float high = whole.corners[0].*of + (whole.corners[1].*of - whole.corners[0].*of) * a[i], low = whole.corners[3].*of + (whole.corners[2].*of - whole.corners[3].*of) * a[i];
            return high + (low - high) * b[i];
        };
        const auto tone = [&](float meme::Color::*of) {
            const float high = whole.corners[0].color.*of + (whole.corners[1].color.*of - whole.corners[0].color.*of) * a[i];
            const float low = whole.corners[3].color.*of + (whole.corners[2].color.*of - whole.corners[3].color.*of) * a[i];
            return high + (low - high) * b[i];
        };
        meme::QuadCorner& corner = part.corners[i];
        corner.x = at(&meme::QuadCorner::x);
        corner.y = at(&meme::QuadCorner::y);
        corner.z = whole.corners[0].z;
        corner.color = meme::Color{ tone(&meme::Color::r), tone(&meme::Color::g), tone(&meme::Color::b), tone(&meme::Color::a) };
    }
    showPiece(part, left, top, right, foot);
}

void snow(double strong, double now, const meme::Rect& place, const std::function<void(meme::Quad&)>& onto)
{
    strong = std::max(0.0, std::min(1.0, strong));
    if (strong <= 0.001 || place.width <= 0.0f || place.height <= 0.0f)
        return;
    const double share = std::min(1.0, place.width * place.height / 480000.0);     // of a whole screen of 800 units
    const int    beat = static_cast<int>(std::floor(std::fmod(now, 3600.0) * 30.0)), count = static_cast<int>((60.0 + 440.0 * strong) * (0.15 + 0.85 * share));
    for (int i = 0; i < count; ++i)
    {
        const float wide = static_cast<float>(1.0 + 7.0 * chance(i, beat + 1) * chance(i, beat + 2)), high = chance(i, beat + 3) < 0.8 ? 1.0f : 2.0f;
        const float left = place.x + static_cast<float>(chance(i * 7, beat)) * (place.width - wide), top = place.y + static_cast<float>(chance(i * 11, beat + 4)) * (place.height - high);
        meme::Quad  dot;
        dot.corners[0].x = dot.corners[3].x = left;
        dot.corners[1].x = dot.corners[2].x = left + wide;
        dot.corners[0].y = dot.corners[1].y = top;
        dot.corners[2].y = dot.corners[3].y = top + high;
        const float tone = chance(i, beat + 5) < 0.3 ? 0.0f : static_cast<float>(0.55 + 0.45 * chance(i, beat + 6));
        for (meme::QuadCorner& corner : dot.corners)
        {
            corner.z = place.z;
            corner.color = meme::Color{ tone, tone, tone, static_cast<float>((0.2 + 0.6 * chance(i, beat + 7)) * strong) };
        }
        keepColours(dot);
        onto(dot);
    }
}

void noSignal(double now, const meme::Rect& place, const std::function<void(meme::Quad&)>& onto)
{
    if (place.width <= 0.0f || place.height <= 0.0f)
        return;
    const int   beat = static_cast<int>(std::floor(std::fmod(now, 3600.0) * 30.0));
    const int   rows = std::max(8, std::min(40, static_cast<int>(place.height / 3.0f)));
    const float high = place.height / static_cast<float>(rows);
    for (int i = 0; i < rows; ++i)
    {
        meme::Quad row;
        row.corners[0].x = row.corners[3].x = place.x;
        row.corners[1].x = row.corners[2].x = place.x + place.width;
        row.corners[0].y = row.corners[1].y = place.y + high * static_cast<float>(i);
        row.corners[2].y = row.corners[3].y = place.y + high * static_cast<float>(i + 1);
        for (int k = 0; k < 4; ++k)
        {
            const float tone = static_cast<float>(0.05 + 0.27 * chance(i * 5 + (k == 1 || k == 2 ? 1 : 0), beat + 8));       // the two ends of a row differ
            row.corners[k].z = place.z;
            row.corners[k].color = meme::Color{ tone, tone, tone * 1.06f, 1.0f };
        }
        keepColours(row);
        onto(row);
    }
    snow(1.0, now, place, onto);
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
