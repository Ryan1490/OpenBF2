// [CHOSEN, not recovered] docs/weather.md
#include "CloudField.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace clouds {

namespace {

inline float bounded(float value, float low, float high) { return value < low ? low : value > high ? high : value; }
inline float mixed(float a, float b, float share) { return a + (b - a) * share; }
inline int   around(int value, int count) { return ((value % count) + count) % count; }

uint32_t scrambled(int x, int y, int z, uint32_t seed)
{
    uint32_t h = static_cast<uint32_t>(x) * 0x8DA6B343u ^ static_cast<uint32_t>(y) * 0xD8163841u ^ static_cast<uint32_t>(z) * 0xCB1AB31Fu;
    h += seed * 0x9E3779B9u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    return h ^ h >> 15;
}

// Smooth noise around 0 with `cells` cubes along x and z and `high` upwards.
float smoothNoise(float u, float v, float w, int cells, int high, uint32_t seed)
{
    const float x = u * cells, y = v * high, z = w * cells;
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y)), iz = static_cast<int>(std::floor(z));
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    float corner[8];
    for (int i = 0; i < 8; ++i)
    {
        const int dx = i & 1, dy = i >> 1 & 1, dz = i >> 2;
        const uint32_t h = scrambled(around(ix + dx, cells), around(iy + dy, high), around(iz + dz, cells), seed);
        // One of the twelve edges of a cube (K. Perlin, "Improving Noise").
        const float a = fx - dx, b = fy - dy, c = fz - dz;
        const uint32_t edge = h & 15u;
        const float first = edge < 8 ? a : b, second = edge < 4 ? b : edge == 12 || edge == 14 ? a : c;
        corner[i] = (edge & 1 ? -first : first) + (edge & 2 ? -second : second);
    }
    const auto eased = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    const float sx = eased(fx), sy = eased(fy), sz = eased(fz);
    const float low = mixed(mixed(corner[0], corner[1], sx), mixed(corner[2], corner[3], sx), sy);
    const float top = mixed(mixed(corner[4], corner[5], sx), mixed(corner[6], corner[7], sx), sy);
    return mixed(low, top, sz);
}

// Round heaps: 1 in the middle of one, 0 where it meets the next (S. Worley, "A Cellular Texture Basis Function").
float heaps(float u, float v, float w, int cells, int high, uint32_t seed)
{
    const float x = u * cells, y = v * high, z = w * cells;
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y)), iz = static_cast<int>(std::floor(z));
    float nearest = 4.0f;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const uint32_t h = scrambled(around(ix + dx, cells), around(iy + dy, high), around(iz + dz, cells), seed);
                const float a = ix + dx + (h & 1023u) / 1024.0f - x;
                const float b = iy + dy + (h >> 10 & 1023u) / 1024.0f - y;
                const float c = iz + dz + (h >> 20 & 1023u) / 1024.0f - z;
                nearest = std::min(nearest, a * a + b * b + c * c);
            }
    return bounded(1.0f - std::sqrt(nearest), 0.0f, 1.0f);
}

float shapeOf(float u, float v, float w)
{
    float soft = 0.0f, share = 1.0f;
    for (int cells = 4, i = 0; i < 4; ++i, cells *= 2, share *= 0.5f)
        soft += share * smoothNoise(u, v, w, cells, cells / 2, 11u + i);
    const float round = 0.56f * heaps(u, v, w, 6, 3, 21u) + 0.29f * heaps(u, v, w, 14, 7, 22u) + 0.15f * heaps(u, v, w, 30, 15, 23u);
    return soft * 0.62f + round;
}

float detailOf(float u, float v, float w)
{
    return 0.55f * heaps(u, v, w, 5, 5, 31u) + 0.3f * heaps(u, v, w, 10, 10, 32u) + 0.15f * heaps(u, v, w, 20, 20, 33u);
}

std::atomic<int>  s_made(0);            // 1: the shapes, 2: the details
std::atomic<bool> s_beside(false);      // the game goes on while they are made

Volume made(int across, int high, float (*value)(float, float, float))
{
    Volume volume;
    volume.across = across;
    volume.high = high;
    const size_t slice = static_cast<size_t>(across) * high, all = slice * across;
    std::vector<float> values(all);
    const auto fill = [&](int from, int to) {
        for (int z = from; z < to; ++z)
            for (int y = 0; y < high; ++y)
                for (int x = 0; x < across; ++x)
                    values[z * slice + y * across + x] = value((x + 0.5f) / across, (y + 0.5f) / high, (z + 0.5f) / across);
    };
    const int cores = static_cast<int>(std::thread::hardware_concurrency()) / (s_beside ? 2 : 1), threads = std::max(1, std::min(16, cores));
    std::vector<std::thread> others;
    for (int i = 1; i < threads; ++i)
        others.emplace_back(fill, across * i / threads, across * (i + 1) / threads);
    fill(0, across / threads);
    for (std::thread& one : others)
        one.join();

    // By rank: every value equally often.
    const float low = *std::min_element(values.begin(), values.end()), top = *std::max_element(values.begin(), values.end());
    const int kBins = 16384;
    std::vector<uint32_t> count(kBins + 1, 0);
    const auto bin = [&](float one) { return static_cast<int>((one - low) / (top - low) * (kBins - 1) + 0.5f); };
    for (const float one : values)
        ++count[bin(one) + 1];
    for (int i = 0; i < kBins; ++i)
        count[i + 1] += count[i];
    volume.texels.resize(all);
    for (size_t i = 0; i < all; ++i)
        volume.texels[i] = static_cast<unsigned char>(255.0 * count[bin(values[i])] / all + 0.5);
    return volume;
}

// As the card reads it, 0 to 1.
float read(const Volume& volume, float u, float v, float w)
{
    const float x = u * volume.across - 0.5f, y = v * volume.high - 0.5f, z = w * volume.across - 0.5f;
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y)), iz = static_cast<int>(std::floor(z));
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    const auto one = [&](int dx, int dy, int dz) {
        return volume.texels[(static_cast<size_t>(around(iz + dz, volume.across)) * volume.high + around(iy + dy, volume.high)) * volume.across
                             + around(ix + dx, volume.across)] / 255.0f;
    };
    const float low = mixed(mixed(one(0, 0, 0), one(1, 0, 0), fx), mixed(one(0, 1, 0), one(1, 1, 0), fx), fy);
    const float top = mixed(mixed(one(0, 0, 1), one(1, 0, 1), fx), mixed(one(0, 1, 1), one(1, 1, 1), fx), fy);
    return mixed(low, top, fz);
}

float shapeAt(float x, float y, float z) { return read(shapes(), x / kShapeAcross, y / kShapeHigh, z / kShapeAcross); }

// --- the same in openbf2_cloudfield.fxh ---
float fieldAt(float x, float z) { return shapeAt(x * 0.21f + 700.0f, 900.0f, z * 0.21f + 2100.0f); }

float density(const Field& field, float x, float y, float z, float high, float broad, const weather::Levels& levels)
{
    const float shape = shapeAt(x + field.drift[0], y + field.drift[1], z + field.drift[2]);
    const float closed = bounded(std::max(levels.cloud * 3.0f - 1.7f, levels.storm), 0.0f, 1.0f);
    const float narrow = high / mixed(0.45f + 0.35f * broad, 1.0f, levels.storm);
    const float least = 1.02f - levels.cloud * (0.55f + 0.45f * broad) - 0.55f * closed + narrow * narrow * mixed(0.5f, 0.3f, closed);
    const float under = high - closed * 0.16f * (1.0f - shape);
    return bounded((shape - least) * mixed(3.4f, 2.4f, closed), 0.0f, 1.0f) * mixed(1.0f, 0.12f + 0.88f * shape * shape, closed)
         * bounded(under * 14.0f, 0.0f, 1.0f) * bounded((1.0f - narrow) * 5.0f, 0.0f, 1.0f);
}

} // namespace

const Volume& shapes()
{
    static const Volume volume = made(128, 64, &shapeOf);
    static const int known = s_made |= 1;
    (void)known;
    return volume;
}

const Volume& details()
{
    static const Volume volume = made(64, 64, &detailOf);
    static const int known = s_made |= 2;
    (void)known;
    return volume;
}

bool shapesMade()
{
    static bool begun = false;
    if (s_made == 3)
        return true;
    if (!begun)
    {
        begun = s_beside = true;
        std::thread([] {
            shapes();
            details();
            s_beside = false;
        }).detach();
    }
    return false;
}

void finishShapes()
{
    for (int i = 0; i < 1000 && s_beside; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

Volume smaller(const Volume& volume)
{
    Volume result;
    result.across = std::max(1, volume.across / 2);
    result.high = std::max(1, volume.high / 2);
    result.texels.resize(static_cast<size_t>(result.across) * result.high * result.across);
    const int stepAcross = volume.across > 1 ? 2 : 1, stepHigh = volume.high > 1 ? 2 : 1;
    size_t to = 0;
    for (int z = 0; z < result.across; ++z)
        for (int y = 0; y < result.high; ++y)
            for (int x = 0; x < result.across; ++x, ++to)
            {
                int sum = 0, count = 0;
                for (int dz = 0; dz < stepAcross; ++dz)
                    for (int dy = 0; dy < stepHigh; ++dy)
                        for (int dx = 0; dx < stepAcross; ++dx, ++count)
                            sum += volume.texels[(static_cast<size_t>(z * stepAcross + dz) * volume.high + y * stepHigh + dy) * volume.across
                                                 + x * stepAcross + dx];
                result.texels[to] = static_cast<unsigned char>((sum + count / 2) / count);
            }
    return result;
}

weather::Levels Field::levelsOver(float x, float z) const
{
    if (!weather)
        return weather::Levels();
    return half > 0.0f ? weather->levelsAt(x / half, z / half) : weather->levels();
}

void place(Field& field, const weather::Layer& layer, float top, float eye)
{
    const float own = top + layer.base;
    field.base = mixed(std::max(own, eye + 350.0f), own, bounded(200.0f * layer.lost, 0.0f, 1.0f));
    field.thickness = layer.deep;
    field.loss = 0.03f * std::max(1.0f, 850.0f / layer.deep);           // a thin cover is as dark as a deep one
}

float sunThrough(const Field& field, const Vec3& place, const Vec3& sun)
{
    const float up = std::max(sun.y, 0.2f);
    const float begin = std::max(field.base, place.y), left = field.base + field.thickness - begin;
    if (left <= 0.0f)
        return 1.0f;                                                    // above them
    const float first = (begin - place.y) / up, through = left / up;
    const float x = place.x + sun.x * first, z = place.z + sun.z * first;
    const float midX = x + 0.3f * through * sun.x, midZ = z + 0.3f * through * sun.z;
    const weather::Levels levels = field.levelsOver(midX, midZ);
    if (levels.cloud <= 0.0f && levels.storm <= 0.0f)
        return 1.0f;
    const float broad = fieldAt(midX + field.drift[0], midZ + field.drift[2]);
    float all = 0.0f;
    for (int i = 0; i < 8; ++i)
    {
        const float share = (i + 0.5f) / 8.0f, y = begin + left * share;
        all += density(field, x + sun.x * through * share, y, z + sun.z * through * share, (y - field.base) / field.thickness, broad, levels);
    }
    return mixed(kShadeKeeps, 1.0f, std::exp(-all * 0.125f * through * field.loss * 0.45f));
}

float sunThroughSand(const weather::Levels& levels)
{
    const weather::Mist sand = weather::sandIn(levels);
    return std::exp(-0.45f * sand.lost * sand.high);
}

float skyGain(const weather::Levels& levels, float sky, float sun, float night)
{
    if (sky < 0.001f)
        return 1.0f;
    const float own = sky + sun, less = bounded(own, 0.4f, 1.0f) * (1.0f - 0.6f * night);
    const float kept = std::pow(mixed(0.9f, 0.76f, bounded(levels.storm, 0.0f, 1.0f)), less);
    const float closed = bounded((kept * own - 0.08f * sun) / sky, 0.6f, 1.5f);         // the last is what thick clouds let through
    const float clouded = mixed(1.0f, closed, bounded(levels.cloud, 0.0f, 1.0f));
    const float through = sunThroughSand(levels);
    return mixed(clouded, bounded((std::pow(0.8f, less) * own - through * sun) / sky, 0.6f, 1.9f), 1.0f - through);
}

// What openbf2_clouds.fx makes of a bright colour, and back: it never gets to the end of the scale.
inline float held(float value)
{
    return value <= 0.55f ? value : 0.55f + 0.42f * (1.0f - std::exp((0.55f - value) / 0.42f));
}
inline float unheld(float value)
{
    return value <= 0.55f ? value : 0.55f - 0.42f * std::log(1.0f - (std::min(value, 0.94f) - 0.55f) / 0.42f);
}
const float kFromBelow = 0.62f;         // of Colours::skyLight, under a closed cover

Colours coloursFor(const weather::Levels& levels, const float fog[3], const float sun[3], float over)
{
    const auto brightness = [](const float* color) { return 0.3f * color[0] + 0.55f * color[1] + 0.15f * color[2]; };
    const float cloud = bounded(levels.cloud, 0.0f, 1.0f), storm = bounded(levels.storm, 0.0f, 1.0f);
    const float white = bounded(std::max(levels.snow, levels.fog), 0.0f, 1.0f), sand = bounded(levels.sand, 0.0f, 1.0f);
    // What a map says itself about a weather counts as soon as there is one. A clear sky is the map's own, whatever it says.
    const float there = bounded(4.0f * std::max(std::max(std::max(cloud, storm), std::max(white, sand)), levels.rain), 0.0f, 1.0f);
    const weather::Paint* const paints = levels.paints;
    const float ofMap = there * bounded(levels.mapColor, 0.0f, 1.0f), brighter = mixed(1.0f, levels.brightness, there);
    // How bright this map has its horizon: by night all is dark. Where it is almost white, clouds are not, or snow would have nothing to
    // stand out from.
    const float own = brightness(fog), day = std::min(own, 0.72f + 0.4f * std::max(0.0f, own - 0.72f));
    const float sunny = std::max(brightness(sun), 0.001f);

    Colours result;
    // How much light is left under them, against the horizon of the map.
    const float left = std::pow((1.0f - 0.06f * cloud) * (1.0f - 0.16f * storm), bounded(day / 0.6f, 0.4f, 1.0f)) * brighter;
    static const float kCool[3] = { 0.95f, 1.0f, 1.06f }, kSand[3] = { 0.82f, 0.66f, 0.47f }, kSnow[3] = { 0.93f, 0.95f, 0.97f };
    // By night the blue is not that of a clear sky but the look of the map, and stays.
    result.night = bounded((0.45f - own) / 0.25f, 0.0f, 1.0f);
    // A colour of a mod is for the day: a dark map has it as dark as its own.
    const float dark = mixed(1.0f, std::min(1.0f, own / 0.45f), result.night);
    const float keeps = std::max(0.7f * result.night, ofMap), hazed = there * paints[weather::OfHaze].share;
    float cool[3], plain[3];
    for (int k = 0; k < 3; ++k)
    {
        const float hue = fog[k] / std::max(own, 0.001f);
        cool[k] = mixed(kCool[k], hue, keeps);
        plain[k] = mixed(1.0f, hue, keeps);
    }
    const float greyed = bounded(std::max(0.9f * std::max(cloud, storm), white), 0.0f, 1.0f);
    result.hazeShare = mixed(std::max(greyed, sand), there, hazed);
    result.hazeUp = 0.03f + 0.02f * cloud + 0.28f * levels.rain + 0.12f * storm + 0.9f * levels.snow + 2.6f * levels.fog + 2.2f * levels.sand;
    const weather::Paint& clouds = paints[weather::OfClouds];
    const float cloudy = std::max(brightness(clouds.color), 0.001f);
    for (int k = 0; k < 3; ++k)
    {
        const float warm = mixed(1.0f, sun[k] / sunny, 0.5f);
        result.sunLight[k] = std::min(1.1f, day * 1.55f) * warm * 0.62f * brighter;
        result.skyLight[k] = day * 1.38f * mixed(mixed(fog[k] / std::max(own, 0.001f), cool[k], 0.35f + 0.55f * cloud), plain[k], 0.4f * white) * left;
        result.glow[k] = 0.5f * (1.0f - cloud) * warm;
        const float air = day * left * mixed(cool[k], plain[k], white);
        const float haze = paints[weather::OfHaze].color[k] * dark;
        result.mist[k] = mixed(fog[k], mixed(air, haze, hazed), std::max(greyed, hazed));
        result.dust[k] = mixed(kSand[k] * day * left * 1.2f, paints[weather::OfSand].color[k] * dark, paints[weather::OfSand].share);
        // Rain is dark before clouds: a mountain in it must not stand out from them like cut paper.
        result.air[k] = mixed(mixed(air * (1.0f - 0.1f * storm), haze, hazed), result.dust[k], sand);
        result.haze[k] = mixed(fog[k], result.air[k], result.hazeShare);
        result.skyLight[k] = mixed(result.skyLight[k], result.dust[k] * 1.25f, 0.7f * sand);
        result.skyLight[k] = mixed(result.skyLight[k], unheld(clouds.color[k] * dark) / kFromBelow, there * clouds.share);
        result.sunLight[k] *= mixed(1.0f, clouds.color[k] / cloudy, there * clouds.share);
        result.within[k] = mixed(0.6f, 1.08f, over) * result.skyLight[k] + mixed(0.04f, 0.5f, over * over) * result.sunLight[k];
        // The light of the day on it is about one and a half: what is painted is as bright as one sees it, but white stays white.
        const weather::Paint& snow = paints[weather::OfSnow];
        result.snow[k] = mixed(kSnow[k], snow.color[k] * (0.7f + 0.3f * std::pow(std::max(snow.color[k], 0.0f), 4.0f)), snow.share);
        result.flake[k] = mixed(1.0f, std::min(1.0f, snow.color[k] / kSnow[k]), snow.share);
    }
    // What comes through flying sand has its colour. A map that gives the light one means that.
    const float dusty = brightness(result.dust);
    for (int k = 0; k < 3; ++k)
    {
        const float hue = dusty > 0.02f ? std::min(1.6f, result.dust[k] / dusty) : 1.0f;
        result.light[k] = brighter * mixed(mixed(1.0f, hue, 0.6f * sand), paints[weather::OfLight].color[k], there * paints[weather::OfLight].share);
    }
    return result;
}

void seeFar(Field& field, const Colours& colours, float over)
{
    const float* const sun = colours.sunLight;
    const float* const sky = colours.skyLight;
    float suns = 0.00001f, skies = 0.00001f, both = 0.0f, ofSun = 0.0f, ofSky = 0.0f;
    for (int k = 0; k < 3; ++k)
    {
        const float color = unheld(colours.haze[k]);
        suns += 1.02f * sun[k] * sun[k];                // a little more: where the two are the same grey, neither is to be huge
        skies += 1.02f * sky[k] * sky[k];
        both += sun[k] * sky[k];
        ofSun += sun[k] * color;
        ofSky += sky[k] * color;
    }
    const float all = suns * skies - both * both;
    field.air[0] = (ofSun * skies - ofSky * both) / all;
    field.air[1] = (ofSky * suns - ofSun * both) / all;
    field.air[2] = 0.00022f * bounded(over, 0.0f, 1.0f);
}

void restOf(const Field& field, const Colours& colours, float rest[3])
{
    for (int k = 0; k < 3; ++k)
        rest[k] = colours.haze[k] - held(field.air[0] * colours.sunLight[k] + field.air[1] * colours.skyLight[k]);
}

void seenAs(const Colours& colours, float cloud[3])
{
    for (int k = 0; k < 3; ++k)
        cloud[k] = held(kFromBelow * colours.skyLight[k]);
}

} // namespace clouds
} // namespace geom
} // namespace hfe
} // namespace dice
