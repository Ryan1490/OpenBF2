// [CHOSEN, not recovered] docs/weather.md
#if !DEDICATED

#include "WeatherTracks.h"

#include "WeatherGround.h"

#include <algorithm>
#include <unordered_map>

namespace dice {
namespace hfe {
namespace weather {

namespace {

const double kFills = 240.0;            // seconds of the heaviest snow that fill a track
const float  kSeen = 250.0f;            // metres from the camera; nobody would tell one further away
const float  kPiece = 0.45f;            // metres of a wheel's track that are one of the list
const float  kLeap = 4.0f;              // a wheel that has gone further has been in the air, or somewhere else

struct Wheel
{
    Vec3   last;
    float  way;
    double seen;                        // seconds of s_time
};

Tracks s_tracks;
Vec3   s_eye = {};
double s_time = 0.0, s_swept = 0.0;
std::unordered_map<const void*, Wheel> s_wheels;

bool within(const Vec3& place, float metres)
{
    const float x = place.x - s_eye.x, z = place.z - s_eye.z;
    return x * x + z * z < metres * metres;
}

void add(Shape shape, const Vec3& place, float alongX, float alongZ, float across, float deep, float way)
{
    Track& track = s_tracks.ring[s_tracks.count % Tracks::kMost];
    track.x = place.x;
    track.z = place.z;
    track.alongX = alongX;
    track.alongZ = alongZ;
    track.across = across;
    track.deep = deep;
    track.way = way;
    track.fallen = static_cast<float>(s_tracks.fallen);
    track.shape = shape;
    ++s_tracks.count;
}

// Turned by where it is: no two look the same.
float turnAt(const Vec3& place) { return std::fmod(std::fabs(place.x * 12.9898f + place.z * 78.233f), 6.2831853f); }

} // namespace

const Tracks& tracks() { return s_tracks; }

void tracksBegin()
{
    s_tracks.count = 0;
    s_tracks.fallen = 0.0;
    ++s_tracks.level;
    s_wheels.clear();
}

void tracksStep(double seconds, float snow, const Vec3& eye)
{
    s_eye = eye;
    s_time += seconds;
    s_tracks.fallen += seconds * snow / kFills;
    if (s_time - s_swept < 20.0)
        return;
    s_swept = s_time;
    for (std::unordered_map<const void*, Wheel>::iterator it = s_wheels.begin(); it != s_wheels.end();)
        if (s_time - it->second.seen > 20.0)
            it = s_wheels.erase(it);
        else
            ++it;
}

void stepped(const Vec3& place, const Vec3& ahead, bool left, bool prone, int material)
{
    const float length = std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z);
    if (!snowLies() || length < 0.01f || !within(place, 0.5f * kSeen) || !snowAt(material, place, 1.0f))
        return;
    const float x = ahead.x / length, z = ahead.z / length;
    if (prone)
    {
        add(Belly, place, 0.55f * x, 0.55f * z, 0.27f, 0.55f, 0.0f);
        return;
    }
    // Beside the middle of him, and a little ahead of it: that is where the foot comes down.
    const float side = left ? -1.0f : 1.0f;
    const Vec3 sole = { place.x + 0.18f * x + 0.105f * side * z, place.y, place.z + 0.18f * z - 0.105f * side * x };
    add(Sole, sole, 0.155f * x, 0.155f * z, 0.062f, 0.8f, side);
}

void rolled(const void* wheel, float mass, const Vec3& place, float up, int material)
{
    if (!snowLies() || !within(place, kSeen))
        return;
    std::pair<std::unordered_map<const void*, Wheel>::iterator, bool> found = s_wheels.insert(std::make_pair(wheel, Wheel()));
    Wheel& one = found.first->second;
    const float x = place.x - one.last.x, z = place.z - one.last.z, y = place.y - one.last.y;
    const float gone = std::sqrt(x * x + z * z);
    if (found.second || gone > kLeap || std::fabs(y) > kLeap || s_time - one.seen > 1.0)
    {
        one.last = place;
        one.way = found.second ? 0.0f : one.way;
        one.seen = s_time;
        return;
    }
    one.seen = s_time;
    if (gone < kPiece)
        return;
    const Vec3 middle = { one.last.x + 0.5f * x, place.y, one.last.z + 0.5f * z };
    if (snowAt(material, middle, up))
    {
        const bool chain = mass > 12000.0f;
        add(chain ? Chain : Tyre, middle, 0.5f * x, 0.5f * z, chain ? 0.26f : mass > 3500.0f ? 0.16f : 0.11f, chain ? 1.0f : 0.85f, one.way);
    }
    one.way = std::fmod(one.way + gone, 1000.0f);
    one.last = place;
}

void blown(const Vec3& place, float radius, float damage, int material)
{
    const float reach = std::min(4.5f, 0.32f * radius * std::min(1.0f, damage / 60.0f));
    if (reach < 0.35f || !snowLies() || !within(place, 2.0f * kSeen) || !snowAt(material, place, 1.0f))
        return;
    const float turn = turnAt(place);
    add(Crater, place, reach * std::sin(turn), reach * std::cos(turn), reach, 1.0f, turn);
}

bool struck(const Vec3& place, float up, float size, int material)
{
    if (!snowLies() || !snowAt(material, place, up))
        return false;
    // What is larger is of an explosion: blown.
    if (size < 0.6f && within(place, 0.5f * kSeen))
    {
        const float turn = turnAt(place), reach = std::max(0.045f, std::min(0.12f, 0.5f * size));
        add(Shot, place, reach * std::sin(turn), reach * std::cos(turn), reach, 0.65f, turn);
    }
    return true;
}

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
