// [CHOSEN, not recovered] docs/maps.md. Where to stand for a picture of a level: around its flags, with something to look at,
// some sky, and nothing in the way. No engine: the caller tells what a line meets. Code/Tests/map_views.cpp
#ifndef GAME_MAPVIEWS_H
#define GAME_MAPVIEWS_H

#include <functional>
#include <vector>

namespace dice {
namespace hfe {
namespace mapviews {

enum What { Sky, Ground, Object, Water };

struct Met
{
    What  what;
    float distance;                         // metres; of the sky, as far as the line went
};

struct Point { float x, y, z; };

struct View
{
    Point at;
    float yaw, pitch;                       // degrees; yaw 0 looks to the north (+z) and grows to the east, pitch grows upwards
};

// What a line from `from` along `direction`, one metre long, meets first within `reach` metres.
typedef std::function<Met(const Point& from, const Point& direction, float reach)> Eye;

Point directionOf(float yaw, float pitch);

// How good a picture from there is; negative: something is in the way, or there is nothing to see. `rays` in a row. `light`
// is where the sun shines to.
float worth(const View& view, const Eye& eye, const Point& light, int rays);

// The best views, the best first, each of another place. `spots` are the flags (their y is not read); `own` are views of the
// one who made the level, taken before others that are as good. Fewer than `count` when the level has no more.
std::vector<View> best(const std::vector<Point>& spots, const std::vector<View>& own, const Eye& eye, const Point& light, int count);

} // namespace mapviews
} // namespace hfe
} // namespace dice

#endif // GAME_MAPVIEWS_H
