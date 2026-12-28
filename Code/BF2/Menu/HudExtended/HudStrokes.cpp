// [CHOSEN, not recovered] See HudStrokes.h.
#include "HudStrokes.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const double kPi = 3.14159265358979323846;

double limited(double value, double low, double high) { return std::max(low, std::min(high, value)); }

double length(const Dot& a) { return std::sqrt(a.x * a.x + a.y * a.y); }

// Points of a line. Most have two or three, and there are hundreds of such lines in a picture: no memory is asked for then.
class Few
{
public:
    explicit Few(size_t most) : m_more(most > kOwn ? most : 0), m_at(most > kOwn ? m_more.data() : m_own) {}
    void       push_back(const Dot& one) { m_at[m_count++] = one; }
    void       pop_back() { --m_count; }
    size_t     size() const { return m_count; }
    bool       empty() const { return !m_count; }
    Dot&       operator[](size_t i) { return m_at[i]; }
    const Dot& operator[](size_t i) const { return m_at[i]; }
    Dot&       front() { return m_at[0]; }
    Dot&       back() { return m_at[m_count - 1]; }

private:
    Few(const Few&) = delete;
    Few& operator=(const Few&) = delete;

    enum { kOwn = 8 };
    Dot              m_own[kOwn];
    std::vector<Dot> m_more;
    Dot*             m_at;
    size_t           m_count = 0;
};

// Round with the clock, as the painter wants it: the back of a quad is not drawn.
void put(Patch& patch, const Brush& brush)
{
    double twice = 0.0;
    for (int i = 0; i < 4; ++i)
        twice += patch.at[i].x * patch.at[(i + 1) % 4].y - patch.at[(i + 1) % 4].x * patch.at[i].y;
    if (twice < 0.0)
    {
        std::swap(patch.at[1], patch.at[3]);
        std::swap(patch.seen[1], patch.seen[3]);
    }
    brush(patch);
}

struct Edge { double radius, seen; };

// Across a stroke of that thickness, from its outer edge inwards: half a pixel of it fades on either side.
int bands(double outer, double thickness, double pixel, Edge (&out)[4])
{
    const double soft = 0.5 * pixel, inner = std::max(0.0, outer - thickness);
    if (inner <= 0.0)
    {
        out[0] = Edge{ outer + soft, 0.0 };
        out[1] = Edge{ std::max(0.0, outer - soft), 1.0 };
        out[2] = Edge{ 0.0, 1.0 };
        return 3;
    }
    const double full = limited(thickness / pixel, 0.0, 1.0);          // thinner than a pixel: fainter
    const double half = 0.5 * std::max(0.0, thickness - pixel), middle = outer - 0.5 * thickness;
    out[0] = Edge{ middle + half + pixel, 0.0 };
    out[1] = Edge{ middle + half, full };
    out[2] = Edge{ std::max(0.0, middle - half), full };
    out[3] = Edge{ std::max(0.0, middle - half - pixel), 0.0 };
    return 4;
}

Dot onRing(const RingLook& look, double radius, double degrees)
{
    const double turn = degrees * kPi / 180.0;
    Dot          out;
    out.x = look.middle.x + radius * std::sin(turn) / look.wide;
    out.y = look.middle.y - radius * std::cos(turn);
    return out;
}

// One unbroken piece, from a to b degrees; its ends fade over a pixel, unless it closes on itself.
void piece(const RingLook& look, double a, double b, bool whole, const Brush& brush)
{
    Edge         edge[4];
    const int    count = bands(look.radius, look.thickness, look.pixel, edge);
    const double way = b - a, size = std::fabs(way);
    if (size < 1.0e-6)
        return;
    // So many steps that no chord is farther than a sixth of a pixel from its arc.
    const double bend = 2.0 * std::acos(limited(1.0 - look.pixel / 6.0 / std::max(look.radius, look.pixel), 0.0, 1.0)) * 180.0 / kPi;
    const int    steps = static_cast<int>(limited(std::ceil(size / std::max(1.0, bend)), 1.0, 256.0));
    const double end = std::min(0.5 * size, 0.5 * look.pixel / std::max(look.radius, look.pixel) * 180.0 / kPi);
    std::vector<std::pair<double, double>> at;                          // degrees, seen
    if (!whole)
        at.emplace_back(way > 0.0 ? a - end : a + end, 0.0);
    for (int i = 0; i <= steps; ++i)
    {
        double part = a + way * i / steps;
        if (!whole && i == 0)
            part += way > 0.0 ? end : -end;
        if (!whole && i == steps)
            part -= way > 0.0 ? end : -end;
        at.emplace_back(part, 1.0);
    }
    if (!whole)
        at.emplace_back(way > 0.0 ? b + end : b - end, 0.0);
    for (size_t i = 0; i + 1 < at.size(); ++i)
        for (int k = 0; k + 1 < count; ++k)
        {
            Patch patch;
            patch.at[0] = onRing(look, edge[k].radius, at[i].first);
            patch.at[1] = onRing(look, edge[k].radius, at[i + 1].first);
            patch.at[2] = onRing(look, edge[k + 1].radius, at[i + 1].first);
            patch.at[3] = onRing(look, edge[k + 1].radius, at[i].first);
            patch.seen[0] = edge[k].seen * at[i].second;
            patch.seen[1] = edge[k].seen * at[i + 1].second;
            patch.seen[2] = edge[k + 1].seen * at[i + 1].second;
            patch.seen[3] = edge[k + 1].seen * at[i].second;
            put(patch, brush);
        }
}

} // anonymous namespace

void ring(const RingLook& look, double first, double last, const Brush& brush)
{
    first = limited(first, 0.0, 1.0);
    last = limited(last, 0.0, 1.0);
    const double way = look.to - look.from, size = std::fabs(way);
    if (last <= first || look.radius <= 0.0 || size < 1.0e-6)
        return;
    const bool full = size >= 359.999;
    const int  parts = std::max(1, look.parts);
    if (parts == 1)
    {
        piece(look, look.from + way * first, look.from + way * last, full && first <= 0.0 && last >= 1.0, brush);
        return;
    }
    const double gap = std::min(look.gap, 0.9 * size / parts) / size;          // as shares of the way
    const double each = (1.0 - gap * (full ? parts : parts - 1)) / parts;
    for (int i = 0; i < parts; ++i)
    {
        const double begin = i * (each + gap) + (full ? 0.5 * gap : 0.0), end = begin + each;
        // The filling goes on over the gaps: a part that is half reached is half filled.
        const double a = std::max(begin, first * (1.0 + 1.0e-9)), b = std::min(end, last);
        if (b > a)
            piece(look, look.from + way * a, look.from + way * b, false, brush);
    }
}

std::vector<Dot> around(const Dot& leftTop, const Dot& rightFoot, double radius, double wide)
{
    wide = std::max(0.01, wide);
    const double high = rightFoot.y - leftTop.y, across = (rightFoot.x - leftTop.x) * wide, r = std::max(0.0, std::min(radius, 0.5 * std::min(high, across)));
    std::vector<Dot> out;
    const int steps = r > 0.0 ? std::max(3, std::min(16, static_cast<int>(3.0 + r * 0.7))) : 0;
    const double middles[4][2] = { { rightFoot.x - r / wide, leftTop.y + r }, { rightFoot.x - r / wide, rightFoot.y - r }, { leftTop.x + r / wide, rightFoot.y - r }, { leftTop.x + r / wide, leftTop.y + r } };
    for (int corner = 0; corner < 4; ++corner)
        for (int i = 0; i <= steps; ++i)
        {
            const double turn = (corner + (steps ? static_cast<double>(i) / steps : 0.0)) * 1.57079632679489662;     // from the top, clockwise
            out.push_back(Dot{ middles[corner][0] + std::sin(turn) * r / wide, middles[corner][1] - std::cos(turn) * r });
        }
    out.push_back(out.front());
    return out;
}

void panel(const Dot& leftTop, const Dot& rightFoot, double radius, double wide, double pixel, const Brush& brush)
{
    if (rightFoot.x <= leftTop.x || rightFoot.y <= leftTop.y)
        return;
    const std::vector<Dot> edge = around(leftTop, rightFoot, radius, wide);
    const Dot              middle = { 0.5 * (leftTop.x + rightFoot.x), 0.5 * (leftTop.y + rightFoot.y) };
    wide = std::max(0.01, wide);
    std::vector<Dot> in, out;
    for (const Dot& one : edge)
    {
        // Half a pixel to each side, towards the middle of its corner or straight across.
        const double x = (one.x - middle.x) * wide, y = one.y - middle.y, halfX = 0.5 * (rightFoot.x - leftTop.x) * wide, halfY = 0.5 * (rightFoot.y - leftTop.y);
        const double r = std::max(0.0, std::min(radius, std::min(halfX, halfY)));
        double       wayX = std::fabs(x) - (halfX - r), wayY = std::fabs(y) - (halfY - r);
        wayX = std::max(0.0, wayX);
        wayY = std::max(0.0, wayY);
        if (r <= 0.0)
            wayX = wayY = 1.0;
        const double far = std::max(1.0e-6, std::hypot(wayX, wayY)), half = 0.5 * pixel;
        const Dot    away = { (x < 0.0 ? -wayX : wayX) / far * half / wide, (y < 0.0 ? -wayY : wayY) / far * half };
        in.push_back(Dot{ one.x - away.x, one.y - away.y });
        out.push_back(Dot{ one.x + away.x, one.y + away.y });
    }
    for (size_t i = 0; i + 1 < edge.size(); ++i)
    {
        Patch fill;
        fill.at[0] = middle;
        fill.at[1] = in[i];
        fill.at[2] = in[i + 1];
        fill.at[3] = middle;
        brush(fill);
        Patch rim;
        rim.at[0] = in[i];
        rim.at[1] = out[i];
        rim.at[2] = out[i + 1];
        rim.at[3] = in[i + 1];
        rim.seen[1] = rim.seen[2] = 0.0;
        brush(rim);
    }
}

void firstOf(std::vector<Dot>& points, double share, double wide)
{
    if (share >= 1.0 || points.size() < 2)
        return;
    const auto length = [&](size_t i) { return std::hypot((points[i].x - points[i - 1].x) * wide, points[i].y - points[i - 1].y); };
    double all = 0.0;
    for (size_t i = 1; i < points.size(); ++i)
        all += length(i);
    double left = all * std::max(0.0, share);
    for (size_t i = 1; i < points.size(); ++i)
    {
        const double piece = length(i);
        if (piece < left)
        {
            left -= piece;
            continue;
        }
        const double part = piece > 0.0 ? left / piece : 0.0;
        points[i].x = points[i - 1].x + (points[i].x - points[i - 1].x) * part;
        points[i].y = points[i - 1].y + (points[i].y - points[i - 1].y) * part;
        points.resize(left > 0.0 ? i + 1 : i);
        break;
    }
    if (points.size() < 2)
        points.clear();
}

void line(const Dot* given, size_t many, const LineLook& look, const Brush& brush)
{
    // Worked out where a unit is as wide as high; points that lie on each other say nothing.
    Few at(many);
    for (size_t i = 0; i < many; ++i)
    {
        Dot here;
        here.x = given[i].x * look.wide;
        here.y = given[i].y;
        if (at.empty() || std::hypot(here.x - at.back().x, here.y - at.back().y) > 1.0e-4)
            at.push_back(here);
    }
    if (look.closed && at.size() > 2 && std::hypot(at.front().x - at.back().x, at.front().y - at.back().y) <= 1.0e-4)
        at.pop_back();
    if (at.size() < 2)
        return;
    const auto lay = [&](const Dot& a, const Dot& b, const Dot& c, const Dot& d, double sa, double sb, double sc, double sd) {
        Patch        patch;
        const Dot*   from[4] = { &a, &b, &c, &d };
        const double seen[4] = { sa, sb, sc, sd };
        for (int i = 0; i < 4; ++i)
        {
            patch.at[i].x = from[i]->x / look.wide;
            patch.at[i].y = from[i]->y;
            patch.seen[i] = seen[i];
        }
        put(patch, brush);
    };
    const bool closed = look.closed && at.size() > 2;
    if (look.arrow > 0.0 && !closed)
    {
        // The head, and the line only as far as its foot.
        const Dot    tip = at.back();
        double       left = look.arrow;
        while (at.size() > 2 && std::hypot(tip.x - at[at.size() - 2].x, tip.y - at[at.size() - 2].y) < look.arrow)
            at.pop_back();
        Dot          way = { tip.x - at[at.size() - 2].x, tip.y - at[at.size() - 2].y };
        const double far = std::max(1.0e-6, length(way));
        way.x /= far;
        way.y /= far;
        left = std::min(left, far);
        const Dot foot = { tip.x - way.x * left, tip.y - way.y * left }, side = { -way.y * 0.45 * look.arrow, way.x * 0.45 * look.arrow };
        at.back() = foot;
        const Dot corner[3] = { tip, { foot.x + side.x, foot.y + side.y }, { foot.x - side.x, foot.y - side.y } };
        lay(corner[0], corner[1], corner[2], corner[2], 1.0, 1.0, 1.0, 1.0);
        for (int i = 0; i < 3; ++i)
        {
            const Dot &a = corner[i], &b = corner[(i + 1) % 3], &c = corner[(i + 2) % 3];
            Dot        out = { b.y - a.y, a.x - b.x };
            const double size = std::max(1.0e-6, length(out)), turned = (c.x - a.x) * out.x + (c.y - a.y) * out.y > 0.0 ? -1.0 : 1.0;
            out.x *= turned * look.pixel / size;
            out.y *= turned * look.pixel / size;
            lay(a, b, { b.x + out.x, b.y + out.y }, { a.x + out.x, a.y + out.y }, 1.0, 1.0, 0.0, 0.0);
        }
        if (at.size() < 2 || std::hypot(at.back().x - at[at.size() - 2].x, at.back().y - at[at.size() - 2].y) < 1.0e-4)
            return;
    }
    const double full = limited(look.thickness / look.pixel, 0.0, 1.0);
    const double half = 0.5 * std::max(0.0, look.thickness - look.pixel), soft = look.pixel;
    const size_t count = at.size();
    // At each point the way across the line, longer at a corner so that both sides stay parallel.
    Few across(count);
    const auto side = [&](size_t a, size_t b) {
        const Dot    way = { at[b].x - at[a].x, at[b].y - at[a].y };
        const double size = std::max(1.0e-6, length(way));
        return Dot{ -way.y / size, way.x / size };
    };
    for (size_t i = 0; i < count; ++i)
    {
        const bool begins = i == 0 && !closed, ends = i + 1 == count && !closed;
        const Dot  a = begins ? side(0, 1) : side((i + count - 1) % count, i), b = ends ? a : side(i, (i + 1) % count);
        Dot        both = { a.x + b.x, a.y + b.y };
        const double size = length(both);
        if (size < 1.0e-3)
        {
            across.push_back(a);
            continue;
        }
        both.x /= size;
        both.y /= size;
        const double reach = std::min(2.5, 1.0 / std::max(0.05, both.x * a.x + both.y * a.y));
        across.push_back(Dot{ both.x * reach, both.y * reach });
    }
    const double away[4] = { half + soft, half, -half, -half - soft }, seen[4] = { 0.0, full, full, 0.0 };
    const auto   beside = [&](size_t i, int k) { return Dot{ at[i].x + across[i].x * away[k], at[i].y + across[i].y * away[k] }; };
    for (size_t i = 0; i + (closed ? 0 : 1) < count; ++i)
    {
        const size_t next = (i + 1) % count;
        for (int k = 0; k < 3; ++k)
            if (half > 0.0 || k != 1)
                lay(beside(i, k), beside(next, k), beside(next, k + 1), beside(i, k + 1), seen[k], seen[k], seen[k + 1], seen[k + 1]);
    }
    if (closed)
        return;
    for (int end = look.arrow > 0.0 ? 1 : 0; end < 2; ++end)                  // both ends fade over a pixel; under a head there is none to see
    {
        const size_t i = end ? 0 : count - 1, other = end ? 1 : count - 2;
        Dot          out = { at[i].x - at[other].x, at[i].y - at[other].y };
        const double size = std::max(1.0e-6, length(out));
        out.x *= look.pixel / size;
        out.y *= look.pixel / size;
        for (int k = 0; k < 3; ++k)
        {
            const Dot a = beside(i, k), b = beside(i, k + 1);
            if (half > 0.0 || k != 1)
                lay(a, b, { b.x + out.x, b.y + out.y }, { a.x + out.x, a.y + out.y }, seen[k], seen[k + 1], 0.0, 0.0);
        }
    }
}

void under(const std::vector<Dot>& points, double floor, double seen, const Brush& brush)
{
    for (size_t i = 0; i + 1 < points.size(); ++i)
    {
        Patch patch;
        patch.at[0] = points[i];
        patch.at[1] = points[i + 1];
        patch.at[2] = Dot{ points[i + 1].x, floor };
        patch.at[3] = Dot{ points[i].x, floor };
        patch.seen[0] = patch.seen[1] = seen;
        patch.seen[2] = patch.seen[3] = 0.25 * seen;
        put(patch, brush);
    }
}

void Course::read(double value, double now)
{
    if (m_values.empty() || now < m_last || now - m_last > m_step * m_most)
    {
        m_values.assign(1, value);
        m_last = now;
    }
    for (; now - m_last >= m_step; m_last += m_step)
        m_values.push_back(value);
    m_now = value;
    if (static_cast<int>(m_values.size()) > m_most)
        m_values.erase(m_values.begin(), m_values.end() - m_most);
}

void Course::points(double now, std::vector<Dot>& out) const
{
    out.clear();
    const double all = m_step * (m_most - 1);
    for (size_t i = 0; i < m_values.size(); ++i)
    {
        const double ago = now - m_last + m_step * static_cast<double>(m_values.size() - 1 - i);
        if (ago <= all)
            out.push_back(Dot{ 1.0 - ago / all, m_values[i] });
    }
    out.push_back(Dot{ 1.0, m_now });
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice
