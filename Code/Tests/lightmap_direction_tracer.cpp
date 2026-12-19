// Checks Geom/LightmapGeneration/DirectionTracer.cpp (the lightmap generator's fast visibility, [CHOSEN, not
// recovered]) against scenes whose shadows are known: needs Direct3D 11, no engine and no game content.
// usage: bf2_lightmap_direction_tracer_check [software]
#include "../BF2/Geom/LightmapGeneration/DirectionTracer.h"
#include "../BF2/Geom/LightmapGeneration/LightmapLamp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace dice::hfe::geom;

namespace {

int g_failures = 0;

void check(bool ok, const char* what, float got = 0.0f)
{
    std::printf("%s  %s (%.4f)\n", ok ? "ok    " : "FAILED", what, static_cast<double>(got));
    if (!ok)
        ++g_failures;
}

const unsigned int kGround = 1;
const unsigned int kObjects = 2;
const unsigned int kOtherVariant = 4;

struct Builder
{
    TracerScene scene;

    void beginRange(unsigned int mask, int texture = -1, bool oneSided = false)
    {
        const TracerRange range = { static_cast<unsigned int>(scene.indices.size()), 0, texture, mask, oneSided };
        scene.ranges.push_back(range);
    }
    void quad(const float* a, const float* b, const float* c, const float* d)
    {
        const unsigned int base = static_cast<unsigned int>(scene.vertices.size());
        const float* const corners[4] = { a, b, c, d };
        const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        for (int i = 0; i < 4; ++i)
        {
            const TracerVertex v = { corners[i][0], corners[i][1], corners[i][2], uv[i][0], uv[i][1] };
            scene.vertices.push_back(v);
        }
        const unsigned int order[6] = { 0, 1, 2, 0, 2, 3 };
        for (int i = 0; i < 6; ++i)
            scene.indices.push_back(base + order[i]);
        scene.ranges.back().indexCount += 6;
    }
    void plate(float x0, float x1, float z0, float z1, float y)
    {
        const float a[3] = { x0, y, z0 }, b[3] = { x1, y, z0 }, c[3] = { x1, y, z1 }, d[3] = { x0, y, z1 };
        quad(a, b, c, d);
    }
    void wall(float x, float z0, float z1, float y0, float y1)
    {
        const float a[3] = { x, y0, z0 }, b[3] = { x, y0, z1 }, c[3] = { x, y1, z1 }, d[3] = { x, y1, z0 };
        quad(a, b, c, d);
    }
    // A grid of 2 m cells over [-half, half] with heights from `height`.
    template <class Height> void ground(float half, Height height, unsigned int mask)
    {
        beginRange(mask);
        const int n = static_cast<int>(half);
        const unsigned int base = static_cast<unsigned int>(scene.vertices.size());
        for (int z = 0; z <= n; ++z)
            for (int x = 0; x <= n; ++x)
            {
                const float px = x * 2.0f - half, pz = z * 2.0f - half;
                const TracerVertex v = { px, height(px, pz), pz, 0, 0 };
                scene.vertices.push_back(v);
            }
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x)
            {
                const unsigned int a = base + z * (n + 1) + x;
                const unsigned int cell[6] = { a, a + n + 1, a + 1, a + 1, a + n + 1, a + n + 2 };
                scene.indices.insert(scene.indices.end(), cell, cell + 6);
                scene.ranges.back().indexCount += 6;
            }
    }
};

TracerSample sampleAt(float x, float y, float z, float nx = 0, float ny = 1, float nz = 0)
{
    const TracerSample s = { { x + 0.02f * nx, y + 0.02f * ny, z + 0.02f * nz }, { nx, ny, nz } };
    return s;
}

std::vector<TracerResult> run(DirectionTracer& tracer, const TracerScene& scene,
                              const std::vector<TracerSample>& samples, const std::vector<TracerLight>& lights,
                              unsigned int mask = ~0u)
{
    std::string error;
    std::vector<TracerResult> results(samples.size());
    const unsigned int count = static_cast<unsigned int>(samples.size());
    const TracerSampleGroup group = { 0, count, mask };
    bool ok = tracer.setScene(scene, error) && tracer.beginSamples(count, error);
    if (ok)
        tracer.setSamples(0, samples.data(), count);
    for (size_t i = 0; ok && i < lights.size(); ++i)
        ok = tracer.trace(lights[i], std::vector<TracerSampleGroup>(1, group), error);
    ok = ok && tracer.readResults(0, count, results.data(), error);
    if (!ok)
    {
        std::printf("FAILED  %s\n", error.c_str());
        ++g_failures;
    }
    return results;
}

TracerLight sun(float elevation, float fov, float distance)
{
    TracerLight light;
    const float e = elevation * 0.017453292f;
    light.direction[0] = std::cos(e);                   // low in +x: a wall shades the ground on its -x side
    light.direction[1] = std::sin(e);
    light.direction[2] = 0.0f;
    light.fovDegrees = fov;
    light.viewDistance = distance;
    return light;
}

TracerLight sky(float fov, float distance)
{
    TracerLight light;
    light.fovDegrees = fov;
    light.viewDistance = distance;
    light.sky = true;
    light.directions = 128;
    light.texel = 0.15f;
    return light;
}

float flat(float, float) { return 0.0f; }
// Millimetre steps, as a 16-bit heightmap at 0.0064 m per step has on a level plain.
float stepped(float x, float z) { return 0.0064f * static_cast<float>((static_cast<int>(x * 7.0f + z * 13.0f) % 3 + 3) % 3); }
float dome(float x, float z) { const float r = 400.0f - x * x - z * z; return r > 0.0f ? std::sqrt(r) * 0.5f : 0.0f; }

void groundCases(DirectionTracer& tracer)
{
    // An open plain under a low sun never shades itself, on the diagonals of its cells included.
    std::vector<TracerSample> samples;
    for (int z = 0; z < 200; ++z)
        for (int x = 0; x < 200; ++x)
            samples.push_back(sampleAt(x * 0.5f - 49.75f, 0.0f, z * 0.5f - 49.75f));
    const std::vector<TracerLight> low(1, sun(21.6f, 2.0f, 500.0f));
    const float expected = std::sin(21.6f * 0.017453292f);
    Builder open;
    open.ground(64.0f, flat, kGround);
    std::vector<TracerResult> r = run(tracer, open.scene, samples, low);
    float worst = 1.0f, mean = 0.0f;
    for (size_t i = 0; i < r.size(); ++i)
    {
        worst = std::min(worst, r[i].direct / expected);
        mean += r[i].direct / expected / static_cast<float>(r.size());
    }
    check(worst > 0.999f && mean < 1.001f, "a level plain is fully lit by a low sun: worst sample", worst);

    Builder rough;
    rough.ground(64.0f, stepped, kGround);
    for (size_t i = 0; i < samples.size(); ++i)
    {
        // The height of the cell's own triangle, as the terrain sampler answers it.
        const float gx = (samples[i].position[0] + 64.0f) * 0.5f, gz = (samples[i].position[2] + 64.0f) * 0.5f;
        const float cx = std::floor(gx), cz = std::floor(gz), fx = gx - cx, fz = gz - cz;
        const float x0 = cx * 2.0f - 64.0f, z0 = cz * 2.0f - 64.0f;
        const float a = stepped(x0, z0), b = stepped(x0 + 2, z0), c = stepped(x0, z0 + 2), d = stepped(x0 + 2, z0 + 2);
        samples[i].position[1] = 0.02f + (fx + fz <= 1.0f ? a + (b - a) * fx + (c - a) * fz
                                                          : d + (c - d) * (1 - fx) + (b - d) * (1 - fz));
    }
    r = run(tracer, rough.scene, samples, low);
    mean = 0.0f;
    for (size_t i = 0; i < r.size(); ++i)
        mean += r[i].direct / expected / static_cast<float>(r.size());
    check(mean > 0.995f, "a plain of 6 mm steps stays lit: mean", mean);

    // The lit side of a dome does not shade itself.
    Builder hill;
    hill.ground(64.0f, dome, kGround);
    std::vector<TracerSample> slope;
    for (int i = 0; i < 400; ++i)
    {
        const float x = 1.0f + 0.03f * static_cast<float>(i), z = 0.37f * static_cast<float>(i % 20) - 3.0f;
        const float gx = (x + 64.0f) * 0.5f, gz = (z + 64.0f) * 0.5f;
        const float cx = std::floor(gx), cz = std::floor(gz), fx = gx - cx, fz = gz - cz;
        const float x0 = cx * 2.0f - 64.0f, z0 = cz * 2.0f - 64.0f;
        const float a = dome(x0, z0), b = dome(x0 + 2, z0), c = dome(x0, z0 + 2), d = dome(x0 + 2, z0 + 2);
        const bool lower = fx + fz <= 1.0f;
        const float y = lower ? a + (b - a) * fx + (c - a) * fz : d + (c - d) * (1 - fx) + (b - d) * (1 - fz);
        float nx = lower ? a - b : c - d, nz = lower ? a - c : b - d;
        const float length = std::sqrt(nx * nx + 4.0f + nz * nz);
        slope.push_back(sampleAt(x, y, z, nx / length, 2.0f / length, nz / length));
    }
    TracerLight flatTerm = sun(21.6f, 2.0f, 500.0f);
    flatTerm.thresholdTerm = true;
    r = run(tracer, hill.scene, slope, std::vector<TracerLight>(1, flatTerm));
    mean = 0.0f;
    for (size_t i = 0; i < r.size(); ++i)
        mean += r[i].direct / static_cast<float>(r.size());
    check(mean > 0.98f, "the sunny side of a hill stays lit: mean", mean);
}

void shadowCases(DirectionTracer& tracer)
{
    // A 10 m wall under a 45 degree sun shades the ground for 10 m on the far side.
    Builder walled;
    walled.ground(64.0f, flat, kGround);
    walled.beginRange(kObjects);
    walled.wall(0.0f, -20.0f, 20.0f, 0.0f, 10.0f);
    std::vector<TracerSample> line;
    for (int i = 0; i < 400; ++i)
        line.push_back(sampleAt(-0.05f - 0.05f * static_cast<float>(i), 0.0f, 0.13f));
    std::vector<TracerResult> r = run(tracer, walled.scene, line, std::vector<TracerLight>(1, sun(45.0f, 0.2f, 500.0f)));
    const float full = std::sin(45.0f * 0.017453292f);
    float edge = 0.0f;
    for (size_t i = 0; i < r.size(); ++i)
        edge += (1.0f - r[i].direct / full) * 0.05f;
    check(std::fabs(edge - 10.0f) < 0.1f, "a 10 m wall's shadow is 10 m long", edge);
    // Within one pixel of the rasterised scene (0.125 m) of the edge, a few directions pass beside it.
    check(r[0].direct < 0.1f && r[4].direct < 0.001f, "the shadow touches the wall's foot", r[0].direct);

    // The light's view distance: a plate 9 m up shades within 10 m, one 11 m up does not, and a plate beyond the
    // distance does not hide a nearer one below it.
    const std::vector<TracerSample> under(1, sampleAt(0.0f, 0.0f, 0.0f));
    const std::vector<TracerLight> near10(1, sky(1.0f, 10.0f));
    Builder nine, eleven, both;
    nine.beginRange(kObjects);   nine.plate(-5, 5, -5, 5, 9.0f);
    eleven.beginRange(kObjects); eleven.plate(-5, 5, -5, 5, 11.0f);
    both.beginRange(kObjects);   both.plate(-5, 5, -5, 5, 60.0f); both.plate(-5, 5, -5, 5, 3.0f);
    check(run(tracer, nine.scene, under, near10)[0].sky < 0.001f, "a roof 9 m up is seen at 10 m");
    check(run(tracer, eleven.scene, under, near10)[0].sky > 0.999f, "a roof 11 m up is not");
    check(run(tracer, both.scene, under, near10)[0].sky < 0.001f, "a far roof does not hide a near one");

    // Ground seen only from above, as the shipped trace draws the terrain: it hides nothing from a sample below it,
    // and a hill still shades the plain behind it.
    const auto hill = [](float x, float z) { return 2.0f * dome(x, z); };
    for (int oneSided = 0; oneSided < 2; ++oneSided)
    {
        Builder covered;
        covered.ground(64.0f, hill, kGround);
        covered.scene.ranges.back().oneSided = oneSided != 0;
        std::vector<TracerSample> two;
        two.push_back(sampleAt(50.0f, -3.0f, 0.0f));
        two.push_back(sampleAt(-30.0f, 0.0f, 0.0f));
        r = run(tracer, covered.scene, two, std::vector<TracerLight>(1, sun(20.0f, 0.2f, 500.0f)));
        check(oneSided ? r[0].direct > 0.3f : r[0].direct == 0.0f,
              oneSided ? "one-sided ground hides nothing from below" : "two-sided ground does", r[0].direct);
        check(r[1].direct == 0.0f, "  and shades the plain behind a hill", r[1].direct);
    }

    // The square cone: a roof edge overhead hides half of it.
    Builder halfRoof;
    halfRoof.beginRange(kObjects);
    halfRoof.plate(0, 50, -50, 50, 5.0f);
    const float half = run(tracer, halfRoof.scene, under, std::vector<TracerLight>(1, sky(45.0f, 100.0f)))[0].sky;
    check(std::fabs(half - 0.5f) < 0.03f, "half a roof hides half the sky cone", half);

    // Alpha: a chequered fence lets half the light through.
    Builder fence;
    TracerAlphaTexture chequer;
    chequer.width = chequer.height = 64;
    chequer.threshold = 127;                // the filtered edge, so the covered half stays one half
    for (unsigned int i = 0; i < 64 * 64; ++i)
        chequer.alpha.push_back(((i / 64 / 8 + i % 64 / 8) & 1) ? 255 : 0);
    fence.scene.textures.push_back(chequer);
    fence.beginRange(kObjects, 0);
    fence.plate(-20, 20, -20, 20, 5.0f);
    std::vector<TracerSample> spread;
    for (int i = 0; i < 400; ++i)
        spread.push_back(sampleAt(0.37f * static_cast<float>(i % 20) - 3.5f, 0.0f, 0.41f * static_cast<float>(i / 20) - 4.0f));
    r = run(tracer, fence.scene, spread, std::vector<TracerLight>(1, sky(45.0f, 100.0f)));
    float mean = 0.0f;
    for (size_t i = 0; i < r.size(); ++i)
        mean += r[i].sky / static_cast<float>(r.size());
    check(std::fabs(mean - 0.5f) < 0.04f, "a half-open fence lets half the sky through", mean);

    // Masks: a sky light without the ground, and a mesh at another level of detail.
    Builder masked;
    masked.beginRange(kGround);
    masked.plate(-5, 5, -5, 5, 3.0f);
    TracerLight noGround = sky(1.0f, 10.0f);
    noGround.mask = ~kGround;
    check(run(tracer, masked.scene, under, std::vector<TracerLight>(1, noGround))[0].sky > 0.999f,
          "a light that ignores the ground is not shaded by it");
    masked.beginRange(kOtherVariant);
    masked.plate(-5, 5, -5, 5, 4.0f);
    check(run(tracer, masked.scene, under, std::vector<TracerLight>(1, noGround), kGround | kObjects)[0].sky > 0.999f,
          "another variant's mesh does not shade a group");
    check(run(tracer, masked.scene, under, std::vector<TracerLight>(1, noGround), kOtherVariant)[0].sky < 0.001f,
          "its own variant's mesh does");
}

void termCases(DirectionTracer& tracer)
{
    Builder far;
    far.beginRange(kObjects);
    far.plate(500, 501, 500, 501, 0.0f);
    std::vector<TracerSample> tilted;
    tilted.push_back(sampleAt(0, 0, 0, 0.6f, 0.8f, 0.0f));
    tilted.push_back(sampleAt(0, 0, 0, 0.0f, -1.0f, 0.0f));
    tilted.push_back(sampleAt(0, 0, 0, 0.9986f, 0.0523f, 0.0f));
    TracerLight light = sky(0.0f, 10.0f);
    light.intensity = 0.66f;
    std::vector<TracerResult> r = run(tracer, far.scene, tilted, std::vector<TracerLight>(1, light));
    check(std::fabs(r[0].sky - 0.8f * 0.66f) < 0.0005f, "the term is the normal's share times the intensity", r[0].sky);
    check(r[1].sky == 0.0f && r[0].direct == 0.0f, "a surface turned away gets none", r[1].sky);
    light.thresholdTerm = true;
    r = run(tracer, far.scene, tilted, std::vector<TracerLight>(1, light));
    check(std::fabs(r[0].sky - 0.66f) < 0.0005f && r[2].sky == 0.0f, "the threshold makes it all or none", r[0].sky);
    light.thresholdTerm = false;
    light.responsePower = 0.25f;
    r = run(tracer, far.scene, tilted, std::vector<TracerLight>(1, light));
    check(std::fabs(r[0].sky - std::pow(0.8f, 0.25f) * 0.66f) < 0.001f, "the phong angle mode's power", r[0].sky);
    light.responsePower = 1.0f;
    light.softness = 1.0f;
    r = run(tracer, far.scene, tilted, std::vector<TracerLight>(1, light));
    check(std::fabs(r[0].sky - 0.9f * 0.66f) < 0.0005f, "softness lifts the term", r[0].sky);
    light.softness = 0.0f;
    light.darkenedBySun = true;
    light.sunDirection[0] = 1.0f; light.sunDirection[1] = 0.0f; light.sunDirection[2] = 0.0f;
    r = run(tracer, far.scene, tilted, std::vector<TracerLight>(1, light));
    check(std::fabs(r[0].sky - 0.4f * 0.8f * 0.66f) < 0.0005f, "the sun's term darkens the sky's", r[0].sky);
    std::vector<TracerLight> two(2, sky(0.0f, 10.0f));
    two[1].sky = false;
    two[1].intensity = 0.5f;
    r = run(tracer, far.scene, tilted, two);
    check(std::fabs(r[0].sky - 0.8f) < 0.0005f && std::fabs(r[0].direct - 0.4f) < 0.0005f, "lights keep to their sums",
          r[0].direct);
    Builder roof;
    roof.beginRange(kObjects);
    roof.plate(-5, 5, -5, 5, 3.0f);
    TracerLight negative = sky(1.0f, 10.0f);
    negative.intensity = -1.0f;
    negative.shadowIntensity = 0.7f;
    const float dark = run(tracer, roof.scene, std::vector<TracerSample>(1, sampleAt(0, 0, 0)),
                           std::vector<TracerLight>(1, negative))[0].sky;
    check(std::fabs(dark + 0.7f) < 0.0005f, "a light without intensity subtracts its shadow", dark);
}

// A part traced again, alone, gives the values the whole gave.
void partCase(DirectionTracer& tracer)
{
    Builder scene;
    scene.ground(200.0f, stepped, kGround);
    scene.beginRange(kObjects);
    for (int i = 0; i < 40; ++i)
    {
        const float x = static_cast<float>((i * 37) % 300) - 150.0f, z = static_cast<float>((i * 71) % 300) - 150.0f;
        scene.wall(x, z - 4.0f, z + 5.0f, 0.0f, 3.0f + static_cast<float>(i % 7));
        scene.plate(x, x + 6.0f, z - 4.0f, z + 5.0f, 3.0f + static_cast<float>(i % 7));
    }
    std::vector<TracerSample> whole;
    for (int z = 0; z < 400; ++z)
        for (int x = 0; x < 400; ++x)
            whole.push_back(sampleAt(x * 0.9f - 180.0f, 0.02f, z * 0.9f - 180.0f));
    std::vector<TracerLight> lights(2, sun(30.0f, 2.0f, 500.0f));
    lights[1] = sky(45.0f, 10.0f);
    const std::vector<TracerResult> all = run(tracer, scene.scene, whole, lights);
    const size_t first = 47 * 400;
    const std::vector<TracerSample> part(whole.begin() + first, whole.begin() + first + 20 * 400);
    const std::vector<TracerResult> again = run(tracer, scene.scene, part, lights);
    float worst = 0.0f, mean = 0.0f;
    for (size_t i = 0; i < again.size(); ++i)
    {
        const float d = std::max(std::fabs(again[i].direct - all[first + i].direct),
                                 std::fabs(again[i].sky - all[first + i].sky));
        worst = std::max(worst, d);
        mean += d / static_cast<float>(again.size());
    }
    check(mean < 0.0005f, "a part traced alone matches the whole: mean difference", mean);
    check(worst < 0.05f, "  and its worst sample", worst);
}

} // anonymous namespace

// A lamp 2 m over a floor, under a ceiling, beside a post.
void lampCase(DirectionTracer& tracer)
{
    LightmapLamp lamp = { { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { 0, 2, 0 }, 5.0f, 8.0f, 2.0f, 1.0f, 0.0f, 1.0f,
                          { 1, 1, 1 }, 500.0f, false, { 0, -1, 0 }, 0.35f };
    const LightmapLampTerm term = { 1.0f, false };
    const float up[3] = { 0, 1, 0 };
    const auto at = [&](const std::vector<float>& around, float x, float y) {
        const float p[3] = { x, y, 0.013f };
        return lampLight(lamp, term, around, 256, p, up);
    };
    std::string error;
    std::vector<float> outdoors, indoors;
    Builder open;
    open.beginRange(kObjects);
    open.plate(-20, 20, -20, 20, 0.0f);
    open.wall(1.0f, -1.0f, 1.0f, 0.0f, 0.75f);
    Builder room = open;
    room.plate(-20, 20, -20, 20, 2.5f);
    const float centre[3] = { 0, 2, 0 };
    const bool drawn = tracer.setScene(open.scene, error) && tracer.distancesAround(centre, ~0u, 256, outdoors, error)
                    && tracer.setScene(room.scene, error) && tracer.distancesAround(centre, ~0u, 256, indoors, error);
    check(drawn, error.empty() ? "a lamp's distances are drawn" : error.c_str());
    if (!drawn)
        return;
    const float down[3] = { 0.01f, -1, 0.01f }, aside[3] = { 1, -1.5f, 0 }, away[3] = { -1, 0.9f, 0.1f };
    check(std::fabs(outdoors[distanceTexel(down, 256)] - 2.0f) < 0.01f, "the floor is 2 m under it", outdoors[distanceTexel(down, 256)]);
    check(std::fabs(outdoors[distanceTexel(aside, 256)] - 1.803f) < 0.02f, "the post's top is seen at its side",
          outdoors[distanceTexel(aside, 256)]);
    check(outdoors[distanceTexel(away, 256)] > 1.0e29f && indoors[distanceTexel(away, 256)] < 1.0f,
          "the sky has no distance, the ceiling has", indoors[distanceTexel(away, 256)]);
    // Under the open sky the whole window is lit: intensity times the attenuation at 2 of 5 m.
    check(std::fabs(at(outdoors, 0.0f, 0.02f) - 2.0f * (1.0f - 1.98f * 1.98f / 25.0f)) < 0.01f, "below it, outdoors",
          at(outdoors, 0.0f, 0.02f));
    // Under a ceiling only the marker sphere is: a 0.1 m circle in a window of 0.1385 m to each side, stretched by the
    // square root of 2 as the shipped trace draws it when it looks straight up.
    const float share = 1.41421356f * 0.78539816f * 0.1f * 0.1f / (0.1385f * 0.1385f);
    check(std::fabs(at(indoors, 0.0f, 0.02f) / at(outdoors, 0.0f, 0.02f) - share) < 0.01f, "below it, in a room",
          at(indoors, 0.0f, 0.02f) / at(outdoors, 0.0f, 0.02f));
    check(at(outdoors, 1.3f, 0.02f) == 0.0f && at(outdoors, 2.0f, 0.02f) > 0.1f, "the post's shadow ends where the lamp shows again",
          at(outdoors, 2.0f, 0.02f));
    check(at(outdoors, 4.7f, 0.02f) == 0.0f, "nothing beyond its radius", at(outdoors, 4.7f, 0.02f));
    lamp.spot = true;
    check(at(indoors, 0.0f, 0.02f) > 0.2f && at(indoors, -1.5f, 0.02f) == 0.0f, "a spot lights its cone", at(indoors, 0.0f, 0.02f));
}

int main(int argc, char** argv)
{
    std::string error;
    DirectionTracer* const tracer = DirectionTracer::create(argc > 1 && std::strcmp(argv[1], "software") == 0, error);
    if (!tracer)
    {
        std::printf("FAILED  no tracer: %s\n", error.c_str());
        return 1;
    }
    std::printf("device: %s, at most %u samples\n", tracer->deviceName().c_str(), tracer->maxSamples());
    groundCases(*tracer);
    shadowCases(*tracer);
    termCases(*tracer);
    partCase(*tracer);
    lampCase(*tracer);
    delete tracer;
    std::printf("%d failed\n", g_failures);
    return g_failures ? 1 : 0;
}
