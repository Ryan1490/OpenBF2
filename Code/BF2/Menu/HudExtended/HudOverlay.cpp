// [CHOSEN, not recovered] See HudOverlay.h.
#include "HudOverlay.h"
#if !DEDICATED
#include "HudExtended.h"
#include "HudHits.h"
#include "HudQuad.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const double kPi = 3.14159265358979323846;
const double kBeyond = 60.0;                    // units: farther than any blow moves the HUD

double share(double value) { return std::max(0.0, std::min(1.0, value)); }

// The mod can name these colours itself: hudBuilder.createColor Hit 1 0.5 0
Colour named(const char* name, float red, float green, float blue)
{
    Colour out;
    out.red = red;
    out.green = green;
    out.blue = blue;
    if (const Colour* const own = colourNamed(name))
        out = *own;
    return out;
}

double sideNow(const Blows::Seen& one) { return (one.side + one.yaw - viewYaw()) * kPi / 180.0; }      // he may have turned since then

} // anonymous namespace

void Overlay::fill(const Dot (&at)[4], const Colour (&colour)[4])
{
    meme::Quad quad;
    for (int i = 0; i < 4; ++i)
    {
        quad.corners[i].x = static_cast<float>(at[i].x);
        quad.corners[i].y = static_cast<float>(at[i].y);
        quad.corners[i].color = meme::Color{ colour[i].red, colour[i].green, colour[i].blue, colour[i].alpha };
    }
    keepColours(quad);
    show(0, quad);
}

void Overlay::draw(const meme::Rect&)
{
    if (!blows().any())
        return;
    const bool before = stayPut(true);          // all of it counts from the true edges: nothing is moved along with them once more
    edge();
    cracks();
    sides();
    sparks();
    flash();
    stayPut(before);
}

// Towards the edges of the screen, most at the side from which it came.
void Overlay::edge()
{
    double around = 0.0, to[4] = { 0.0, 0.0, 0.0, 0.0 };             // left, top, right, foot
    for (const Blows::Seen& one : blows().seen(Blow::Edge, clock().now))
    {
        const double strong = one.strength * (1.0 - one.gone / one.seconds);
        if (!one.sided)
        {
            around = std::max(around, strong);
            continue;
        }
        const double turn = sideNow(one), way[4] = { -std::sin(turn), std::cos(turn), std::sin(turn), -std::cos(turn) };
        for (int i = 0; i < 4; ++i)
            to[i] = std::max(to[i], strong * (0.2 + 0.8 * std::max(0.0, way[i])));
    }
    Colour      colour = named("Hit", 0.85f, 0.1f, 0.06f);
    const Edges all = wholeScreen();
    const double deep = 130.0;
    for (int i = 0; i < 4; ++i)
    {
        const double strong = share(std::max(around, to[i])) * 0.75;
        if (strong <= 0.004)
            continue;
        Colour full = colour, none = colour;
        full.alpha = static_cast<float>(colour.alpha * strong);
        none.alpha = 0.0f;
        const double in = i % 2 ? deep : deep * 1.4;
        const Dot    at[4][4] = {
            { { all.left, all.top }, { all.left + in, all.top + in }, { all.left + in, all.bottom - in }, { all.left, all.bottom } },
            { { all.left, all.top }, { all.right, all.top }, { all.right - in, all.top + in }, { all.left + in, all.top + in } },
            { { all.right - in, all.top + in }, { all.right, all.top }, { all.right, all.bottom }, { all.right - in, all.bottom - in } },
            { { all.left + in, all.bottom - in }, { all.right - in, all.bottom - in }, { all.right, all.bottom }, { all.left, all.bottom } } };
        const Colour tones[4][4] = { { full, none, none, full }, { full, full, none, none }, { none, full, full, none }, { none, none, full, full } };
        fill(at[i], tones[i]);
        // And on beyond the edge: the blow that shakes the HUD moves this along with it.
        const Dot    beyond[4][4] = {
            { { all.left - kBeyond, all.top - kBeyond }, { all.left, all.top }, { all.left, all.bottom }, { all.left - kBeyond, all.bottom + kBeyond } },
            { { all.left - kBeyond, all.top - kBeyond }, { all.right + kBeyond, all.top - kBeyond }, { all.right, all.top }, { all.left, all.top } },
            { { all.right, all.top }, { all.right + kBeyond, all.top - kBeyond }, { all.right + kBeyond, all.bottom + kBeyond }, { all.right, all.bottom } },
            { { all.left, all.bottom }, { all.right, all.bottom }, { all.right + kBeyond, all.bottom + kBeyond }, { all.left - kBeyond, all.bottom + kBeyond } } };
        const Colour same[4] = { full, full, full, full };
        fill(beyond[i], same);
    }
}

void Overlay::sides()
{
    const Colour colour = named("Hit", 1.0f, 0.35f, 0.27f);
    for (const Blows::Seen& one : blows().seen(Blow::Side, clock().now))
    {
        if (!one.sided)
            continue;
        const double degrees = sideNow(one) * 180.0 / kPi, come = share(one.gone / 0.12), gone = share((one.seconds - one.gone) / (0.45 * one.seconds));
        RingLook     look;
        look.wide = unitShape(m_system);
        look.pixel = pixelSize();
        look.radius = 128.0 - 14.0 * (1.0 - (1.0 - come) * (1.0 - come));
        look.thickness = 7.0;
        look.from = degrees - 24.0;
        look.to = degrees + 24.0;
        Colour tone = colour;
        tone.alpha *= static_cast<float>(gone * share(0.4 + one.strength));
        ring(look, 0.0, 1.0, brush(tone));
        look.radius += 6.0 + 7.0 * come;
        look.thickness = 1.6;
        look.from = degrees - 30.0;
        look.to = degrees + 30.0;
        tone.alpha *= 0.65f;
        ring(look, 0.0, 1.0, brush(tone));
    }
}

// The picture of the mod, or lines that run out from where the glass has been hit.
void Overlay::cracks()
{
    const std::vector<Blows::Seen> seen = blows().seen(Blow::Crack, clock().now);
    const size_t                   first = seen.size() > 3 ? seen.size() - 3 : 0;            // of many the last three
    for (size_t k = first; k < seen.size(); ++k)
    {
        const Blows::Seen& one = seen[k];
        Colour             colour = named("HitCrack", 0.88f, 0.93f, 0.97f);
        colour.alpha *= static_cast<float>(share(one.gone / 0.05) * share((one.seconds - one.gone) / std::min(1.0, 0.4 * one.seconds)) * share(0.45 + one.strength));
        const double shaped = std::max(0.01f, unitShape(m_system)), turn = one.sided ? one.side * kPi / 180.0 : chance(one.which, 5) * 2.0 * kPi, far = 90.0 + 130.0 * chance(one.which, 6);
        const Dot    middle = { std::sin(turn) * far * 1.25 / shaped, -std::cos(turn) * far * 0.8 };
        if (const meme::TextureHandle picture = crackPicture())
        {
            const double size = 230.0;
            meme::Rect   place = { static_cast<float>(middle.x - size / shaped), static_cast<float>(middle.y - size), static_cast<float>(2.0 * size / shaped), static_cast<float>(2.0 * size), m_depth };
            meme::Quad   quad(&place, m_clip);
            for (meme::QuadCorner& corner : quad.corners)
                corner.color = meme::Color{ colour.red, colour.green, colour.blue, colour.alpha };
            keepColours(quad);
            show(picture, quad);
            continue;
        }
        LineLook look;
        look.wide = shaped;
        look.pixel = pixelSize();
        const int rays = 11, seed = one.which * 131;
        for (int i = 0; i < rays; ++i)
        {
            double           way = (i + 0.4 * (chance(i, seed + 3) - 0.5)) / rays * 2.0 * kPi;
            std::vector<Dot> points(1, middle);
            const int        count = 4 + static_cast<int>(chance(i, seed + 4) * 5.0);
            for (int j = 0; j < count; ++j)
            {
                const double step = (22.0 + 38.0 * chance(i * 17 + j, seed + 5)) * (0.6 + 0.6 * share(one.strength));
                points.push_back(Dot{ points.back().x + std::cos(way) * step / shaped, points.back().y + std::sin(way) * step });
                way += (chance(i * 31 + j, seed + 6) - 0.5) * 0.7;
            }
            for (size_t j = 0; j + 1 < points.size(); ++j)              // thinner and thinner
            {
                Colour tone = colour;
                tone.alpha *= static_cast<float>(1.0 - 0.75 * j / points.size());
                look.thickness = std::max(0.5, 1.7 - 0.22 * j);
                line({ points[j], points[j + 1] }, look, brush(tone));
            }
        }
        for (int r = 0; r < 3; ++r)
            for (int i = 0; i < rays; ++i)
            {
                if (chance(i + r * 40, seed + 9) < 0.4)
                    continue;
                const double from = i * 2.0 * kPi / rays, to = (i + 1) * 2.0 * kPi / rays, size = (22.0 + 26.0 * r) * (0.85 + 0.3 * chance(i, seed + r));
                Colour       tone = colour;
                tone.alpha *= 0.55f;
                look.thickness = 0.7;
                line({ { middle.x + std::cos(from) * size / shaped, middle.y + std::sin(from) * size }, { middle.x + std::cos(to) * size / shaped, middle.y + std::sin(to) * size } }, look, brush(tone));
            }
    }
}

void Overlay::sparks()
{
    const Edges all = wholeScreen();
    for (const Blows::Seen& one : blows().seen(Blow::Spark, clock().now))
    {
        const double shaped = std::max(0.01f, unitShape(m_system)), left = share((1.0 - one.gone / one.seconds) * 1.3) * share(0.4 + one.strength);
        const int    beat = static_cast<int>(one.gone * 20.0) * 13 + one.which * 77;
        LineLook     look;
        look.wide = shaped;
        look.pixel = pixelSize();
        for (int i = 0; i < 4; ++i)
        {
            const int        seed = beat + i * 101;
            std::vector<Dot> points(1, Dot{ all.left + (all.right - all.left) * chance(seed, 1), all.top });
            while (points.back().y < all.bottom && points.size() < 24)
                points.push_back(Dot{ points.back().x + (chance(seed + static_cast<int>(points.size()), 2) - 0.5) * 120.0 / shaped, points.back().y + 24.0 + 42.0 * chance(seed + static_cast<int>(points.size()), 3) });
            Colour glow = named("HitSpark", 0.65f, 0.9f, 1.0f);
            glow.alpha *= static_cast<float>(0.16 * left);
            look.thickness = 9.0;
            line(points, look, brush(glow));
            glow.alpha = static_cast<float>(0.95 * left);
            look.thickness = 1.2 + 1.4 * chance(seed, 4);
            line(points, look, brush(glow));
        }
    }
}

void Overlay::flash()
{
    const double strong = motion() * blows().level(Blow::White, clock().now);
    if (strong <= 0.004)
        return;
    const Edges all = wholeScreen();
    Colour      colour = named("HitFlash", 1.0f, 1.0f, 1.0f);
    colour.alpha *= static_cast<float>(share(strong) * 0.8);
    const Colour same[4] = { colour, colour, colour, colour };
    fill({ { all.left - kBeyond, all.top - kBeyond }, { all.right + kBeyond, all.top - kBeyond }, { all.right + kBeyond, all.bottom + kBeyond }, { all.left - kBeyond, all.bottom + kBeyond } }, same);
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
