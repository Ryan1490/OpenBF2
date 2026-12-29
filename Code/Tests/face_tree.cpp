// [CHOSEN, not recovered] The tree of boxes over the faces of a level (Geom/Lamps/FaceTree.h) finds the same face as whoever asks all of them. docs/lamps.md
#include "../BF2/Geom/Lamps/FaceTree.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace dice::hfe::geom::lamps;

namespace {

int s_failed = 0;
void check(bool good, const char* what)
{
    if (!good) { ++s_failed; std::printf("FAILED: %s\n", what); }
}

float allOf(const std::vector<float>& corners, const float* from, const float* way, float least, float most)
{
    FaceTree    one;
    float       best = most;
    const int   count = static_cast<int>(corners.size() / 9);
    for (int i = 0; i < count; ++i)
    {
        const float* const c = &corners[9 * static_cast<std::size_t>(i)];
        const double a[3] = { c[3] - c[0], c[4] - c[1], c[5] - c[2] }, b[3] = { c[6] - c[0], c[7] - c[1], c[8] - c[2] };
        const double p[3] = { way[1] * b[2] - way[2] * b[1], way[2] * b[0] - way[0] * b[2], way[0] * b[1] - way[1] * b[0] };
        const double det = a[0] * p[0] + a[1] * p[1] + a[2] * p[2];
        if (std::fabs(det) < 1e-9) continue;
        const double t[3] = { from[0] - c[0], from[1] - c[1], from[2] - c[2] };
        const double u = (t[0] * p[0] + t[1] * p[1] + t[2] * p[2]) / det;
        const double q[3] = { t[1] * a[2] - t[2] * a[1], t[2] * a[0] - t[0] * a[2], t[0] * a[1] - t[1] * a[0] };
        const double v = (way[0] * q[0] + way[1] * q[1] + way[2] * q[2]) / det;
        if (u < 0 || v < 0 || u + v > 1) continue;
        const double away = (b[0] * q[0] + b[1] * q[1] + b[2] * q[2]) / det;
        if (away > least && away < best) best = static_cast<float>(away);
    }
    return best;
}

void face(std::vector<float>& to, float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz)
{
    const float all[9] = { ax, ay, az, bx, by, bz, cx, cy, cz };
    to.insert(to.end(), all, all + 9);
}

} // namespace

int main()
{
    std::mt19937 random(7);
    std::uniform_real_distribution<float> place(-50.0f, 50.0f), side(-4.0f, 4.0f), one(-1.0f, 1.0f);
    std::vector<float> corners;
    for (int i = 0; i < 3000; ++i)
    {
        const float x = place(random), y = place(random), z = place(random);
        face(corners, x, y, z, x + side(random), y + side(random), z + side(random), x + side(random), y + side(random), z + side(random));
    }
    // A floor and a wall along the axes, faces without a size, and many on top of each other.
    face(corners, -60, -10, -60, 60, -10, -60, 60, -10, 60);
    face(corners, -60, -10, -60, 60, -10, 60, -60, -10, 60);
    face(corners, 5, -10, -60, 5, 20, -60, 5, 20, 60);
    face(corners, 1, 1, 1, 1, 1, 1, 1, 1, 1);
    for (int i = 0; i < 100; ++i) face(corners, 10, 0, 0, 12, 0, 0, 10, 2, 0);
    FaceTree tree;
    buildFaceTree(&corners[0], 0, static_cast<int>(corners.size() / 9), tree);
    check(tree.faces.size() == corners.size() / 9 - 1, "every face with a size is in it once");
    unsigned faces = 0;
    for (std::size_t i = 0; i < tree.nodes.size(); ++i)
    {
        check(tree.nodes[i].next > i && tree.nodes[i].next <= tree.nodes.size(), "one goes on forwards");
        faces += tree.nodes[i].faces & 15u;
    }
    check(faces == tree.faces.size(), "the leaves have all of them");
    int wrong = 0, met = 0;
    for (int i = 0; i < 4000; ++i)
    {
        const float from[3] = { place(random), place(random), place(random) };
        float way[3] = { one(random), one(random), one(random) };
        if (i % 10 == 0) { way[0] = 0; way[1] = -1; way[2] = 0; }
        if (i % 10 == 1) { way[0] = 1; way[1] = 0; way[2] = 0; }
        const float length = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        for (float& w : way) w /= length;
        const float a = meets(tree, from, way, 0.1f, 80.0f), b = allOf(corners, from, way, 0.1f, 80.0f);
        met += b < 80.0f;
        wrong += std::fabs(a - b) > 0.002f;
    }
    std::printf("4000 lines, %d meet something, %d wrong; %u nodes for %u faces\n", met, wrong, static_cast<unsigned>(tree.nodes.size()), static_cast<unsigned>(tree.faces.size()));
    check(wrong <= 2, "the tree finds what the list finds");      // an edge that one of the two just misses
    std::vector<float> large;
    for (int i = 0; i < 300000; ++i)
    {
        const float x = 4 * place(random), y = 0.2f * place(random), z = 4 * place(random);
        face(large, x, y, z, x + side(random), y + side(random), z + side(random), x + side(random), y + side(random), z + side(random));
    }
    const std::chrono::steady_clock::time_point begins = std::chrono::steady_clock::now();
    buildFaceTree(&large[0], 0, 300000, tree);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begins).count();
    std::printf("300000 faces: %.0f ms, %u nodes\n", ms, static_cast<unsigned>(tree.nodes.size()));
    check(ms < 4000.0, "it does not take forever");
    std::printf(s_failed ? "%d failed\n" : "all passed\n", s_failed);
    return s_failed ? 1 : 0;
}
