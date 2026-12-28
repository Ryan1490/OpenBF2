// [CHOSEN, not recovered] docs/hud-extended.md. Rings, lines and arrow heads as quads with soft edges: they are smooth in any size, without a picture and without
// a shader. No engine here: Code/Tests/hud_strokes.cpp; the editor draws with the same.
#ifndef MENU_HUDEXTENDED_HUDSTROKES_H
#define MENU_HUDEXTENDED_HUDSTROKES_H

#include <cstddef>
#include <functional>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

struct Dot { double x = 0.0, y = 0.0; };

struct Patch                                    // a quad: its corners go round, with how much is seen at each
{
    Dot    at[4];
    double seen[4] = { 1.0, 1.0, 1.0, 1.0 };
};
typedef std::function<void(const Patch&)> Brush;

struct RingLook
{
    Dot    middle;
    double radius = 10.0, thickness = 2.0;      // to its outer edge; thickness 0 or beyond the radius: a disc
    double from = 0.0, to = 360.0;              // degrees, clockwise from the top; a `to` below `from` goes the other way
    int    parts = 1;
    double gap = 0.0;                           // degrees between two parts
    double wide = 1.0;                          // how wide a unit is against its height: the ring stays round
    double pixel = 1.0;                         // units in one pixel of the screen
};
// Of the ring, from the share `first` to the share `last` of its way.
void ring(const RingLook& look, double first, double last, const Brush& brush);

struct LineLook
{
    double thickness = 1.0, wide = 1.0, pixel = 1.0;
    double arrow = 0.0;                         // the size of its head, 0: none
    bool   closed = false;
};
void line(const Dot* points, std::size_t count, const LineLook& look, const Brush& brush);
inline void line(const std::vector<Dot>& points, const LineLook& look, const Brush& brush) { line(points.data(), points.size(), look, brush); }

// A sheet with round corners, `radius` in units high. Its edge is soft over one pixel.
void panel(const Dot& leftTop, const Dot& rightFoot, double radius, double wide, double pixel, const Brush& brush);
// The line around it, for `line` (closed).
std::vector<Dot> around(const Dot& leftTop, const Dot& rightFoot, double radius, double wide);

// The beginning of a line, as much of its length as `share` says.
void firstOf(std::vector<Dot>& points, double share, double wide);

// What lies between a line and `floor`, thinner towards it.
void under(const std::vector<Dot>& points, double floor, double seen, const Brush& brush);

// The course of a value: so many readings over so many seconds.
class Course
{
public:
    void set(double seconds, int most) { m_step = seconds / (most > 1 ? most - 1 : 1); m_most = most; }
    void read(double value, double now);
    void forget() { m_values.clear(); }
    // From the oldest at 0 to the newest at 1, against the time that they stand for.
    void points(double now, std::vector<Dot>& out) const;

private:
    std::vector<double> m_values;               // the newest last, `m_step` seconds apart
    double              m_step = 0.05, m_last = 0.0, m_now = 0.0;
    int                 m_most = 120;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDSTROKES_H
