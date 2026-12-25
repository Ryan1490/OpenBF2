// [TEMP] Content-free tests of issue #33's intentional layout policy.
// System pointers are identity tokens, never dereferenced. This does not model a renderer,
// publish HUD nodes, or claim native gameplay coverage.
#include "../BF2/Menu/HudWidescreen.h"
#include "../BF2/External/BFMeme/TransformLayout.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

// [TEMP] The framework's callback storage only. Production owns it in TransformNode.cpp;
// this fixture links the real HUD policy without the renderer/Node publication dependencies.
namespace dice { namespace meme { TransformBoundsFilter transformBoundsFilter = nullptr; } }
namespace ws = dice::hfe::hud::widescreen;
using dice::meme::Rect;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.002f; }
float pixelX(float x, float canvas, float pixels) { return (x / canvas + 0.5f) * pixels; }
}
int main()
{
    int firstToken, secondToken;
    auto* first = reinterpret_cast<dice::meme::System*>(&firstToken);
    auto* second = reinterpret_cast<dice::meme::System*>(&secondToken);
    ws::attach(first);
    check(!ws::enabled(first), "no HUD policy before mod selection");
    ws::configureMod("mods/xpack");
    ws::attach(first);
    check(!ws::enabled(first), "Special Forces uses its own layout");
    ws::configureMod("Mods\\BF2\\");
    ws::attach(first);
    check(ws::enabled(first) && dice::meme::transformBoundsFilter, "vanilla HUD installs policy");
    check(!ws::enabled(second) && ws::width(second) == 800.0f, "other UI systems stay unchanged");

    // Golden logical widths include 4:3, 5:4, 16:10, 16:9, 2560x1080 and 32:9; resize back last.
    const float cases[][3] = {{800,600,800}, {1280,1024,800}, {1920,1200,960}, {1920,1080,1066.666667f},
        {2560,1080,1422.222222f}, {5120,1440,2133.333333f}, {800,600,800}};
    for (const auto& row : cases) {
        ws::updateViewport(first, row[0], row[1]);
        check(near(ws::width(first), row[2]), "golden canvas width after resolution change");
        const float canvas = ws::width(first);
        const float scale = row[0] / canvas;
        const Rect authored = {-400, -300, 800, 600, 7};
        Rect left = authored, right = authored, overlay = authored, center = authored;
        ws::adjustBounds(first, "Chat", left);
        ws::adjustBounds(first, "IngameHudRight", right);
        ws::adjustBounds(first, "WhiteOutScreen", overlay);
        ws::adjustBounds(first, "Crosshair", center);
        check(near(pixelX(left.x, canvas, row[0]), 0), "chat anchor reaches left screen edge");
        check(near(pixelX(right.x + right.width, canvas, row[0]), row[0]),
            "right group reaches right screen edge");
        check(near(pixelX(overlay.x, canvas, row[0]), 0)
            && near(pixelX(overlay.x + overlay.width, canvas, row[0]), row[0]),
            "fullscreen overlay spans both screen edges");
        check(center.x == authored.x && center.width == authored.width,
            "unknown/centered nodes retain authored geometry");
        check(left.y == -300 && right.height == 600 && overlay.z == 7,
            "vertical geometry and depth are unchanged");
        if (row[0] / row[1] >= 4.0f / 3.0f)
            check(near(scale * 100, row[1] / 6), "100-unit square has equal pixel width/height");
        for (int frame = 0; frame < 100; ++frame) {
            Rect next = authored;
            ws::adjustBounds(first, "Chat", next);
            check(next.x == left.x && next.width == left.width, "no per-frame offset accumulation");
        }
    }
    // openbf2.hud.zone: the edges of the HUD are those of a narrower screen, a picture for the whole one still covers it.
    ws::updateViewport(first, 2560, 1080, 16.0f / 9.0f);
    {
        Rect right = {-400, -300, 800, 600, 7}, overlay = right;
        ws::adjustBounds(first, "IngameHudRight", right);
        ws::adjustBounds(first, "WhiteOutScreen", overlay);
        check(near(ws::width(first), 1422.222222f) && near(ws::reach(first), 1066.666667f) && near(ws::edgeOffset(first), 133.333333f), "a zone of 16:9 on 21:9");
        check(near(right.x + right.width, 533.333333f) && near(overlay.x, -711.111111f) && near(overlay.width, 1422.222222f), "its edges, and the whole screen");
        check(ws::spread(first) == 1.0f, "nothing else is made wider");
    }
    ws::updateViewport(first, 2560, 1080, 1.0f);
    check(ws::reach(first) == 800.0f, "never within the 800 units");
    ws::updateViewport(first, 1920, 1080, 32.0f / 9.0f);
    check(near(ws::reach(first), 1066.666667f), "a zone wider than the screen is the screen");
    {
        int thirdToken;
        auto* third = reinterpret_cast<dice::meme::System*>(&thirdToken);
        ws::configureMod("mods/other");
        ws::attach(third);
        check(ws::attached(third) && !ws::enabled(third), "another mod keeps its own places");
        ws::updateViewport(third, 2560, 1080);
        check(ws::width(third) == 800.0f && ws::spread(third) == 1.0f, "its 800 units reach over the whole screen");
        ws::updateViewport(third, 2560, 1080, 4.0f / 3.0f);
        check(near(ws::width(third), 1422.222222f) && near(ws::spread(third), 1.777778f) && ws::edgeOffset(third) == 0.0f, "or over a zone in its middle");
        ws::updateViewport(third, 2560, 1080, 4.0f / 3.0f, true);
        check(ws::width(third) == 800.0f, "one whose shader has a factor does it there");
        ws::detach(third);
        check(!ws::attached(third) && ws::width(third) == 800.0f, "and is forgotten");
        ws::configureMod("mods/bf2");
    }

    ws::updateViewport(first, 1920, 1080);
    const float valid = ws::width(first);
    ws::updateViewport(first, 1920, 0);
    ws::updateViewport(first, -1, 1080);
    ws::updateViewport(first, std::numeric_limits<float>::infinity(), 1080);
    ws::updateViewport(first, 1920, std::numeric_limits<float>::quiet_NaN());
    check(ws::width(first) == valid, "minimized/invalid viewports preserve last valid layout");
    check(std::strcmp(ws::parentFor("TicketInfo"), "IngameHudRight") == 0
        && std::strcmp(ws::parentFor("VoipList"), "IngameHudLeft") == 0
        && !ws::parentFor("Crosshair"), "representative vanilla parenting rules");
    check(ws::makeMovable("BottomRightStaticHud") && !ws::makeMovable("Crosshair"),
        "only named edge groups become movable");
    ws::attach(second);
    ws::detach(first);
    check(!ws::enabled(first) && ws::enabled(second) && dice::meme::transformBoundsFilter,
        "closing one HUD preserves another live policy");
    ws::detach(second);
    check(!dice::meme::transformBoundsFilter, "last close removes callback");
    ws::attach(first);
    check(ws::width(first) == 800, "recreated HUD starts without stale resolution");
    ws::detach(first);
    ws::configureMod("mods/custom");
    ws::attach(first);
    check(!ws::enabled(first), "a custom mod does not inherit the vanilla layout");
    ws::configureMod("mods/bf2");
    ws::attach(first);
    check(ws::enabled(first), "returning to vanilla automatically restores its layout");
    ws::detach(first);
    std::printf("Widescreen HUD policy: %u/%u checks passed.\n", checks-failures, checks);
    return failures ? 1 : 0;
}
