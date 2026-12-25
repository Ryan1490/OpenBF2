// What a layer of the HUD does to a quad (Menu/HudExtended/HudWarp.h): nothing while its strength is 0, and never more than it may.
#include "../BF2/Menu/HudExtended/HudWarp.h"

#include <cmath>
#include <cstdio>
#include <vector>

// Of the engine only this (External/BFMeme/Quad.cpp): a white quad that is blended by how much is seen of it.
dice::meme::Quad::Quad() : clip(nullptr), blend(1), state08(7), state0c(8), state10(-1), state14(-1), state18(0), texture2(0)
{
    for (std::uint32_t& one : state20)
        one = 0;
    for (QuadCorner& corner : corners)
        corner.color = Color{ 1.0f, 1.0f, 1.0f, 1.0f };
}

using namespace dice::hfe::hud::extended;
namespace meme = dice::meme;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("hud warp: %s\n", what);
}

meme::Quad quadOf(float x, float y, float width, float height)
{
    meme::Quad quad;
    const float at[4][2] = { { x, y }, { x + width, y }, { x + width, y + height }, { x, y + height } };
    for (int i = 0; i < 4; ++i)
    {
        quad.corners[i].x = at[i][0];
        quad.corners[i].y = at[i][1];
        quad.corners[i].z = 0.0f;
    }
    return quad;
}

struct Drawn { meme::Quad quad; meme::Rect clip; bool clipped; };

std::vector<Drawn> drawn(const Warps& warps, const meme::Quad& quad, bool pieces = true)
{
    std::vector<Drawn> out;
    warps.draw(quad, pieces, [&](meme::Quad& one) {
        Drawn now = { one, one.clip ? *one.clip : meme::Rect(), one.clip != nullptr };
        out.push_back(now);
    });
    return out;
}

bool sound(const std::vector<Drawn>& all)
{
    for (const Drawn& one : all)
    {
        for (const meme::QuadCorner& corner : one.quad.corners)
            if (!std::isfinite(corner.x) || !std::isfinite(corner.y) || std::fabs(corner.x) > 2000.0f || std::fabs(corner.y) > 2000.0f || corner.color.a < 0.0f || corner.color.a > 1.001f)
                return false;
        if (one.clipped && !(one.clip.width > 0.0f && one.clip.height > 0.0f))
            return false;
    }
    return true;
}

} // anonymous namespace

int main()
{
    Warp named;
    check(warpNamed("glitch", named) && named == Warp::Glitch && warpNamed("Blur", named) && named == Warp::Blur && !warpNamed("blu", named) && !warpNamed("", named), "their names");

    const meme::Quad quad = quadOf(-100.0f, -40.0f, 200.0f, 80.0f);
    Warps            warps;
    check(!warps.any(), "none is none");
    std::vector<Drawn> one = drawn(warps, quad);
    check(one.size() == 1 && one[0].quad.corners[2].x == 100.0f && one[0].quad.corners[2].color.a == 1.0f && !one[0].clipped, "without strength the quad is as it was");

    for (int which = 0; which < static_cast<int>(Warp::Count); ++which)
        for (double strength : { 0.02, 0.5, 1.0, 7.0, -3.0 })
            for (double now = 0.0; now < 4.0; now += 0.037)
            {
                Warps some;
                some.strong[which] = strength;
                some.now = now;
                const std::vector<Drawn> all = drawn(some, quad);
                if (!sound(all) || all.empty() || all.size() > 400)
                {
                    check(false, "a warp goes beyond what it may");
                    now = 9.0;
                }
            }

    // A torn picture is whole: its strips lie side by side, without a hole and without covering each other.
    warps.strong[static_cast<int>(Warp::Glitch)] = 1.0;
    for (double now = 0.0; now < 8.0; now += 0.31)
    {
        warps.now = now;
        double height = 0.0;
        for (const Drawn& part : drawn(warps, quad))
            if (part.quad.state0c == 8)
                height += part.clipped ? part.clip.height : 80.0;
        check(std::fabs(height - 80.0) < 0.01, "the strips of a torn picture add up to it");
    }
    // One with a clip of its own is never seen beyond it by more than it moves.
    meme::Quad       cut = quad;
    const meme::Rect hole = { -20.0f, -10.0f, 40.0f, 20.0f, 0.0f };
    cut.clip = &hole;
    for (const Drawn& part : drawn(warps, cut))
        check(part.clipped && part.clip.width <= 40.01f && part.clip.height <= 20.01f, "a clip stays as large as it was");

    Warps glass;
    glass.strong[static_cast<int>(Warp::Curve)] = 1.0;
    const std::vector<Drawn> pieces = drawn(glass, quadOf(-400.0f, -300.0f, 800.0f, 600.0f));
    float uv[4];
    check(pieces.size() == 144 && pieceOf(pieces[0].quad, uv) && uv[0] == 0.0f && std::fabs(uv[2] - 1.0f / 12.0f) < 1.0e-6f, "a large picture is cut into pieces");
    check(pieces[0].quad.corners[0].x > -400.0f && pieces[0].quad.corners[0].y > -300.0f, "its corners come in");
    check(drawn(glass, quadOf(-400.0f, -300.0f, 800.0f, 600.0f), false).size() == 1, "a letter is not cut");
    bool joined = true;
    for (int i = 0; i + 1 < 12; ++i)
        joined = joined && pieces[i].quad.corners[1].x == pieces[i + 1].quad.corners[0].x && pieces[i].quad.corners[1].y == pieces[i + 1].quad.corners[0].y;
    check(joined, "and the pieces hold together");

    const auto high = [&](const Warps& some, double& all) {
        all = 0.0;
        bool inside = true;
        for (const Drawn& part : drawn(some, quad))
            if (part.quad.state0c == 8)
            {
                all += part.clipped ? static_cast<double>(part.clip.width) * part.clip.height : 200.0 * 80.0;
                inside = inside && (!part.clipped || (part.clip.x >= -100.01f && part.clip.x + part.clip.width <= 100.01f));
            }
        return inside;
    };
    double surface = 0.0;
    Warps  lines;
    lines.strong[static_cast<int>(Warp::Lines)] = 1.0;
    check(high(lines, surface) && std::fabs(surface - 16000.0) < 0.5, "the lines of an old screen leave the picture whole");
    Warps lost;
    lost.strong[static_cast<int>(Warp::Lost)] = 1.0;
    double least = 1.0e9, most = 0.0;
    for (double now = 0.0; now < 20.0; now += 0.21)
    {
        lost.now = now;
        check(high(lost, surface), "what is left stays where it was");
        least = std::min(least, surface);
        most = std::max(most, surface);
    }
    check(least < 6000.0 && most < 12000.0, "squares of it are lost, more and less of them");
    Warps astray;
    astray.strong[static_cast<int>(Warp::Blocks)] = 1.0;
    astray.now = 3.3;
    high(astray, surface);
    check(std::fabs(surface - 16000.0) < 0.5, "squares that go astray are all still there");
    Warps rolls;
    rolls.strong[static_cast<int>(Warp::Roll)] = 1.0;
    rolls.top = -40.0f;
    rolls.foot = 40.0f;
    for (double now = 0.05; now < 3.0; now += 0.11)
    {
        rolls.now = now;
        for (const Drawn& part : drawn(rolls, quad))
            check(part.clipped && part.clip.y >= -40.01f && part.clip.y + part.clip.height <= 40.01f, "a picture that rolls stays in its frame");
    }
    Warps grey;
    grey.strong[static_cast<int>(Warp::Grey)] = 1.0;
    meme::Quad red = quad;
    for (meme::QuadCorner& corner : red.corners)
        corner.color = meme::Color{ 1.0f, 0.2f, 0.1f, 1.0f };
    const Drawn plain = drawn(grey, red)[0];
    check(plain.quad.corners[0].color.r == plain.quad.corners[0].color.g && plain.quad.corners[0].color.g == plain.quad.corners[0].color.b, "without its colours");

    int        dots = 0;
    bool       within = true;
    const auto count = [&](meme::Quad& dot) {
        ++dots;
        for (const meme::QuadCorner& corner : dot.corners)
            within = within && corner.x >= -100.01f && corner.x <= 100.01f && corner.y >= -40.01f && corner.y <= 40.01f;
    };
    const meme::Rect place = { -100.0f, -40.0f, 200.0f, 80.0f, 0.0f };
    snow(0.0, 1.0, place, count);
    check(dots == 0, "no snow is none");
    snow(1.0, 1.0, place, count);
    check(dots > 20 && dots < 500 && within, "snow falls where the part is");
    // Without any signal nothing of the last picture is left: rows that hide all of the place, one below the other.
    int   rows = 0;
    float foot = place.y;
    bool  whole = true;
    noSignal(1.0, place, [&](meme::Quad& one) {
        if (one.corners[1].x - one.corners[0].x < place.width - 0.01f)
            return;
        ++rows;
        whole = whole && std::fabs(one.corners[0].y - foot) < 0.01f && one.corners[0].x == place.x && one.corners[0].color.a == 1.0f;
        foot = one.corners[2].y;
    });
    check(rows >= 8 && rows <= 40 && whole && std::fabs(foot - (place.y + place.height)) < 0.01f, "no signal covers all of the picture");
    meme::Quad piece = quad;
    pieceOfQuad(piece, quad, 0.25f, 0.5f, 0.75f, 1.0f);
    check(piece.corners[0].x == -50.0f && piece.corners[0].y == 0.0f && piece.corners[2].x == 50.0f && piece.corners[2].y == 40.0f && pieceOf(piece, uv) && uv[0] == 0.25f && uv[3] == 1.0f, "a piece of a quad has its piece of the picture");

    if (!s_failed)
        std::printf("hud warp: all right\n");
    return s_failed != 0;
}
