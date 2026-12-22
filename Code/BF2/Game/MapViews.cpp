// [CHOSEN, not recovered] See MapViews.h.

#include "MapViews.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace mapviews {

namespace {

const float kRadian = 0.0174532925f;
const float kReach = 900.0f;                // metres; the fog of most levels is nearer
const float kAcross = 84.0f, kUp = 40.0f;   // degrees that a picture shows, roughly
const std::size_t kMostSpots = 16;

struct Candidate
{
    View  view;
    Point target;
    float worth, bonus;
};

// 0 outside of `from` and `to`, 1 between `low` and `high`.
float within(float value, float from, float low, float high, float to)
{
    if (value <= from || value >= to)
        return 0.0f;
    return value < low ? (value - from) / (low - from) : value > high ? (to - value) / (to - high) : 1.0f;
}

bool better(const Candidate& a, const Candidate& b) { return a.worth > b.worth; }

} // anonymous namespace

Point directionOf(float yaw, float pitch)
{
    const float flat = std::cos(pitch * kRadian);
    const Point direction = { std::sin(yaw * kRadian) * flat, std::sin(pitch * kRadian), std::cos(yaw * kRadian) * flat };
    return direction;
}

float worth(const View& view, const Eye& eye, const Point& light, int rays)
{
    const int rows = (std::max)(3, rays / 2 + 1);
    int       sky = 0, objects = 0, close = 0, solid = 0;
    float     sum = 0.0f, squares = 0.0f;
    for (int row = 0; row < rows; ++row)
        for (int i = 0; i < rays; ++i)
        {
            const float yaw = view.yaw + kAcross * ((i + 0.5f) / rays - 0.5f), pitch = view.pitch + kUp * ((row + 0.5f) / rows - 0.5f);
            const Met met = eye(view.at, directionOf(yaw, (std::max)(-89.0f, (std::min)(89.0f, pitch))), kReach);
            if (met.what == Sky)
            {
                ++sky;
                continue;
            }
            if (met.distance < 10.0f)
                ++close;
            if (met.what == Object && met.distance >= 10.0f && met.distance < 350.0f)
                ++objects;
            const float far = std::log((std::max)(1.0f, met.distance));
            sum += far;
            squares += far * far;
            ++solid;
        }
    const float all = static_cast<float>(rays * rows), near = close / all;
    if (near > 0.12f || !solid)
        return -1.0f;
    const float mean = sum / solid, spread = std::sqrt((std::max)(0.0f, squares / solid - mean * mean));
    const Point ahead = directionOf(view.yaw, 0.0f);
    const float length = std::sqrt(light.x * light.x + light.z * light.z);
    const float lit = length > 0.01f ? 0.5f + 0.5f * (ahead.x * light.x + ahead.z * light.z) / length : 0.5f;  // the sun behind us
    return 1.2f * within(sky / all, 0.0f, 0.2f, 0.45f, 0.8f) + 1.6f * within(objects / all, 0.0f, 0.3f, 0.6f, 0.95f)
         + 0.7f * (std::min)(1.0f, spread / 1.2f) + 0.35f * lit - 3.0f * near;
}

std::vector<View> best(const std::vector<Point>& spots, const std::vector<View>& own, const Eye& eye, const Point& light, int count)
{
    static const float kAway[3] = { 45.0f, 85.0f, 140.0f }, kRise[3] = { 9.0f, 20.0f, 38.0f };
    const Point down = { 0.0f, -1.0f, 0.0f };
    std::vector<Candidate> all;
    for (const View& view : own)
    {
        Candidate one;
        one.view = view;
        const Point ahead = directionOf(view.yaw, view.pitch);
        one.target.x = view.at.x + ahead.x * 85.0f;
        one.target.y = view.at.y;
        one.target.z = view.at.z + ahead.z * 85.0f;
        one.bonus = 0.35f;
        one.worth = worth(view, eye, light, 5);
        if (one.worth >= 0.0f)
            one.worth += one.bonus;
        all.push_back(one);
    }
    const std::size_t looked = (std::min)(spots.size(), kMostSpots);
    for (std::size_t s = 0; s < looked; ++s)
    {
        const Point& spot = spots[s * spots.size() / looked];
        const Point above = { spot.x, 1500.0f, spot.z };
        const Met floor = eye(above, down, 3000.0f);
        if (floor.what == Sky)
            continue;
        const float height = above.y - floor.distance;
        for (int far = 0; far < 3; ++far)
            for (int turn = 0; turn < 12; ++turn)
            {
                Candidate one;
                const float yaw = turn * 30.0f + far * 10.0f;
                const Point ahead = directionOf(yaw, 0.0f);
                one.view.at.x = spot.x - ahead.x * kAway[far];
                one.view.at.z = spot.z - ahead.z * kAway[far];
                const Point over = { one.view.at.x, above.y, one.view.at.z };
                const Met below = eye(over, down, 3000.0f);
                if (below.what == Sky)
                    continue;                       // beyond the edge of the terrain
                one.view.at.y = (std::max)(height + kRise[far], over.y - below.distance + 4.0f);
                one.view.yaw = yaw;
                one.view.pitch = 3.0f - std::atan2(one.view.at.y - height - 4.0f, kAway[far]) / kRadian;   // the horizon above the middle
                one.target = spot;
                one.bonus = 0.0f;
                one.worth = worth(one.view, eye, light, 5);
                all.push_back(one);
            }
    }
    // A closer look at the best of them.
    std::sort(all.begin(), all.end(), better);
    if (all.size() > 24)
        all.resize(24);
    for (Candidate& one : all)
        if (one.worth >= 0.0f)
        {
            one.worth = worth(one.view, eye, light, 13);
            if (one.worth >= 0.0f)
                one.worth += one.bonus;
        }
    std::vector<View> chosen;
    while (static_cast<int>(chosen.size()) < count && !all.empty())
    {
        const std::vector<Candidate>::iterator top = std::min_element(all.begin(), all.end(), better);
        if (top->worth < 0.0f)
            break;
        const Candidate taken = *top;
        chosen.push_back(taken.view);
        all.erase(top);
        for (Candidate& one : all)
        {
            const float x = one.target.x - taken.target.x, z = one.target.z - taken.target.z;
            one.worth -= 1.6f * std::exp(-(x * x + z * z) / (2.0f * 120.0f * 120.0f));
        }
    }
    return chosen;
}

} // namespace mapviews
} // namespace hfe
} // namespace dice
