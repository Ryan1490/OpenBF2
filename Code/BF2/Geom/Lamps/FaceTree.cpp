// [CHOSEN, not recovered] See FaceTree.h.
#include "FaceTree.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {

namespace {

const int   kBins = 16, kLeaf = 4;      // faces of a leaf, but for those that cannot be told apart
const float kStep = 1.3f;               // what looking at a box costs, a face being 1

struct Box
{
    float low[3] = { 1.0e30f, 1.0e30f, 1.0e30f }, high[3] = { -1.0e30f, -1.0e30f, -1.0e30f };
    void  take(const Box& other)
    {
        for (int k = 0; k < 3; ++k)
        {
            low[k] = std::min(low[k], other.low[k]);
            high[k] = std::max(high[k], other.high[k]);
        }
    }
    void take(const float* point)
    {
        for (int k = 0; k < 3; ++k)
        {
            low[k] = std::min(low[k], point[k]);
            high[k] = std::max(high[k], point[k]);
        }
    }
    float side() const                  // half of what its sides measure
    {
        const float x = high[0] - low[0], y = high[1] - low[1], z = high[2] - low[2];
        return x < 0.0f ? 0.0f : x * y + y * z + z * x;
    }
};

struct One { Box box; float middle[3]; int face; };

struct Builder
{
    std::vector<One>       all;
    std::vector<TreeNode>& nodes;
    std::vector<int>       order;

    void leaf(int node, int from, int to)
    {
        nodes[node].faces = static_cast<unsigned>(order.size()) * 16u + static_cast<unsigned>(to - from);
        for (int i = from; i < to; ++i) order.push_back(all[i].face);
        nodes[node].next = static_cast<unsigned>(nodes.size());
    }

    // The nodes of a box lie behind it, so that "inside" is always the next one.
    void build(int from, int to, int deep)
    {
        const int node = static_cast<int>(nodes.size());
        nodes.push_back(TreeNode());
        Box box, middles;
        for (int i = from; i < to; ++i) { box.take(all[i].box); middles.take(all[i].middle); }
        std::memcpy(nodes[node].low, box.low, sizeof(box.low));
        std::memcpy(nodes[node].high, box.high, sizeof(box.high));
        nodes[node].faces = 0;
        const int count = to - from;
        if (count <= 2 || deep > 48) { split(node, from, to, deep, count); return; }

        float best = 1.0e30f;
        int   bestAxis = -1, bestBin = 0;
        for (int axis = 0; axis < 3; ++axis)
        {
            const float wide = middles.high[axis] - middles.low[axis];
            if (!(wide > 1.0e-4f)) continue;
            Box   boxes[kBins];
            int   many[kBins] = {};
            const float scale = kBins / wide * 0.9999f;
            for (int i = from; i < to; ++i)
            {
                const int bin = std::min(static_cast<int>((all[i].middle[axis] - middles.low[axis]) * scale), kBins - 1);
                boxes[bin].take(all[i].box);
                ++many[bin];
            }
            float right[kBins];
            Box   after;
            int   manyAfter = 0;
            for (int bin = kBins - 1; bin > 0; --bin)
            {
                after.take(boxes[bin]);
                manyAfter += many[bin];
                right[bin] = manyAfter ? after.side() * manyAfter : 0.0f;
            }
            Box before;
            int manyBefore = 0;
            for (int bin = 1; bin < kBins; ++bin)
            {
                before.take(boxes[bin - 1]);
                manyBefore += many[bin - 1];
                if (!manyBefore || manyBefore == count) continue;
                const float cost = before.side() * manyBefore + right[bin];
                if (cost < best) { best = cost; bestAxis = axis; bestBin = bin; }
            }
        }
        const float whole = std::max(box.side(), 1.0e-12f);
        if (bestAxis < 0 || (count <= 15 && best / whole + kStep >= static_cast<float>(count)))
        {
            split(node, from, to, deep, count);
            return;
        }
        const float low = middles.low[bestAxis], scale = kBins / (middles.high[bestAxis] - low) * 0.9999f;
        const int   middle = static_cast<int>(std::partition(all.begin() + from, all.begin() + to, [&](const One& one) {
            return std::min(static_cast<int>((one.middle[bestAxis] - low) * scale), kBins - 1) < bestBin; }) - all.begin());
        build(from, middle, deep + 1);
        build(middle, to, deep + 1);
        nodes[node].next = static_cast<unsigned>(nodes.size());
    }

    // A leaf, or halves of what no box can tell apart.
    void split(int node, int from, int to, int deep, int count)
    {
        if (count <= 15) { leaf(node, from, to); return; }
        build(from, from + count / 2, deep + 1);
        build(from + count / 2, to, deep + 1);
        nodes[node].next = static_cast<unsigned>(nodes.size());
    }
};

} // namespace

void buildFaceTree(const float* corners, const unsigned* colours, int count, FaceTree& tree)
{
    tree.nodes.clear();
    tree.faces.clear();
    Builder builder = { std::vector<One>(), tree.nodes, std::vector<int>() };
    builder.all.reserve(static_cast<std::size_t>(std::max(count, 0)));
    for (int face = 0; face < count; ++face)
    {
        const float* const c = corners + 9 * static_cast<std::size_t>(face);
        const float a[3] = { c[3] - c[0], c[4] - c[1], c[5] - c[2] }, b[3] = { c[6] - c[0], c[7] - c[1], c[8] - c[2] };
        const float n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
        const float size = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
        if (!(size > 1.0e-10f) || !(size < 1.0e20f)) continue;
        One one;
        for (int k = 0; k < 3; ++k) one.box.take(c + 3 * k);
        for (int k = 0; k < 3; ++k) one.middle[k] = 0.5f * (one.box.low[k] + one.box.high[k]);
        one.face = face;
        builder.all.push_back(one);
    }
    if (builder.all.empty()) return;
    tree.nodes.reserve(builder.all.size());
    builder.build(0, static_cast<int>(builder.all.size()), 0);
    tree.faces.reserve(builder.order.size());
    for (const int face : builder.order)
    {
        const float* const c = corners + 9 * static_cast<std::size_t>(face);
        TreeFace made;
        for (int k = 0; k < 3; ++k)
        {
            made.corner[k] = c[k];
            made.a[k] = c[3 + k] - c[k];
            made.b[k] = c[6 + k] - c[k];
        }
        made.colour = colours ? colours[face] : 0x808080u;
        made.b0 = made.b1 = 0.0f;
        tree.faces.push_back(made);
    }
}

float meets(const FaceTree& tree, const float* from, const float* way, float least, float most, int* which)
{
    if (which) *which = -1;
    float over[3];
    for (int k = 0; k < 3; ++k) over[k] = 1.0f / (std::fabs(way[k]) > 1.0e-7f ? way[k] : way[k] < 0.0f ? -1.0e-7f : 1.0e-7f);
    const unsigned all = static_cast<unsigned>(tree.nodes.size());
    for (unsigned at = 0; at < all;)
    {
        const TreeNode& node = tree.nodes[at];
        float in = least, out = most;
        for (int k = 0; k < 3; ++k)
        {
            const float a = (node.low[k] - from[k]) * over[k], b = (node.high[k] - from[k]) * over[k];
            in = std::max(in, std::min(a, b));
            out = std::min(out, std::max(a, b));
        }
        if (in > out) { at = node.next; continue; }
        if (!node.faces) { ++at; continue; }
        for (unsigned i = node.faces >> 4, end = i + (node.faces & 15u); i < end; ++i)
        {
            const TreeFace& f = tree.faces[i];
            const float p[3] = { way[1] * f.b[2] - way[2] * f.b[1], way[2] * f.b[0] - way[0] * f.b[2], way[0] * f.b[1] - way[1] * f.b[0] };
            const float det = f.a[0] * p[0] + f.a[1] * p[1] + f.a[2] * p[2];
            if (std::fabs(det) < 1.0e-9f) continue;
            const float t[3] = { from[0] - f.corner[0], from[1] - f.corner[1], from[2] - f.corner[2] };
            const float u = (t[0] * p[0] + t[1] * p[1] + t[2] * p[2]) / det;
            if (u < 0.0f || u > 1.0f) continue;
            const float q[3] = { t[1] * f.a[2] - t[2] * f.a[1], t[2] * f.a[0] - t[0] * f.a[2], t[0] * f.a[1] - t[1] * f.a[0] };
            const float v = (way[0] * q[0] + way[1] * q[1] + way[2] * q[2]) / det;
            if (v < 0.0f || u + v > 1.0f) continue;
            const float away = (f.b[0] * q[0] + f.b[1] * q[1] + f.b[2] * q[2]) / det;
            if (away > least && away < most) { most = away; if (which) *which = static_cast<int>(i); }
        }
        at = node.next;
    }
    return most;
}

} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice
