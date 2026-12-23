// [CHOSEN, not recovered] Ryan1490/OpenBF2#14. Handles are borrowed from Ref2System.
#pragma once
#if !DEDICATED
#include "../Core/System.h"
#include "../Game/IGameLogic.h"
#include "../Game/Objects/GameLogicComp/AbilityRadarDisplay.h"
#include "../External/BFMeme/Quad.h"
#include "../External/BFMeme/System.h"
#include "../External/BFMeme/Effect.h"
#include <cstdio>
#include <cstring>

namespace dice { namespace meme { namespace radarArt {
namespace radar = hfe::world::radar;
struct Cache
{
    System* system = nullptr;
    std::map<std::string, TextureHandle> textures;
    TextureHandle load(System* owner, const std::string& path)
    {
        if (owner != system) { textures.clear(); system = owner; }
        auto it = textures.find(path);
        if (it != textures.end()) return it->second;
        auto t = owner->loadTexture(path.c_str(), true);
        if (!t || owner->getTextureWidth(t) <= 0 || owner->getTextureHeight(t) <= 0)
        {
            std::fprintf(stderr, "Radar HUD: unavailable texture %s\n", path.c_str());
            t = 0;
        }
        textures.emplace(path, t);
        return t;
    }
};
inline Cache& cache() { static Cache state; return state; }
inline TextureHandle layer(System* system, const radar::Art& art, const char* key, TextureHandle fallback = 0)
{
    auto it = art.textures.find(key);
    if (it != art.textures.end())
        if (auto t = cache().load(system, it->second)) return t;
    if (std::strcmp(key, "trail") == 0) return layer(system, art, "sweep", fallback);
    return fallback;
}
inline TextureHandle contact(System* system, const radar::Art& art, radar::Kind kind, TextureHandle fallback)
{
    const char* const types[] = {"","infantry","tank","apc","lightvehicle","artillery","mobileaa",
                                "stationaryweapon","helicopter","aircraft","drone","boat","ship"};
    auto t = layer(system, art, "contact", fallback);
    return kind > radar::Unknown && kind <= radar::Ship ? layer(system, art, types[kind], t) : t;
}
inline float flash(const radar::Art& art, const radar::Mark& mark, double now)
{
    if (!art.flash || mark.acquired < 0 || now >= mark.expires) return 0.f;
    const double t = (std::min)(1., (std::max)(0., (now-mark.acquired)/art.flash));
    return float((1.-t)*(1.-t));
}
inline float alpha(const radar::Art& art, const radar::Mark& mark, double now)
{
    if (now >= mark.expires) return 0.f;
    if (!art.fade) return 1.f;
    const double duration = (std::min)(double(art.fade), mark.expires - mark.measured);
    if (duration <= 0.) return 0.f;
    const double t = (std::min)(1., (mark.expires-now)/duration);
    return float(t*t*(3.-2.*t));
}

// [CHOSEN, not recovered] #20. Emit radial strokes in screen space without
// asking the mod for a stock UAV or commander icon. Cap pulse work per panel.
template<class Line>
void strokes(bool pulse, float angle, float radius, float opacity, Line line)
{
    if (!(radius > 0) || !(opacity > 0)) return;
    if (!pulse) { line(angle, 0.f, radius, 1.4f, opacity); return; }
    if (radius <= 1.f) return;
    for (int j = -12; j < 12; ++j)
        line(j*.261799388f, (std::max)(0.f, radius-2.f), radius, 1.5f, opacity);
}

// [CHOSEN, not recovered] #14. Both draws read the same scaled engine clock.
// Preserve the fractional remainder across ticks, including multi-tick frames.
// A stalled simulation can never advance the beam by more than one tick.
struct SweepClock
{
    double previous = -1., world = -1., remainder = 0.;
    double sample(double now, double exact, double step, bool paused)
    {
        const double delta = exact - previous;
        const double ticks = now - world;
        if (previous < 0 || delta < 0 || ticks < 0 || ticks > .25 || (ticks > 0 && delta > .25))
            remainder = 0.;
        else if (!paused && delta <= .25)
            remainder = (std::max)(0., (std::min)(step, remainder + delta - ticks));
        previous = exact;
        world = now;
        return remainder;
    }
};
inline double sweepOffset(double now)
{
    static SweepClock clock;
    return hfe::g_system ? clock.sample(now, hfe::g_system->getExactTime(),
        hfe::WorldPref::getTickTime(), hfe::gameLogic && hfe::gameLogic->getPause()) : 0.;
}
inline float bearing(float angle, float yaw, float reference)
{
    return angle + (yaw - reference);
}
// A maximum of three trail copies. Sample phase locally, including sector reversals.
template<class Draw>
void sweep(const radar::Panel& p, const radar::Art& style, Draw draw, double offset = 0.)
{
    if (!p.active || p.mode == radar::Continuous || !(p.period > 0)) return;
    const double cycles = p.phase + offset / p.period;
    const double head = cycles - std::floor(cycles);
    if (p.mode == radar::Pulse)
    {
        const float span = (std::min)(style.pulse,p.period);
        if (span > 0 && head*p.period < span)
        {
            const float u = float(head*p.period/span);
            draw("pulse", 0.f, u, (1.f-u)*(1.f+u));
        }
        return;
    }
    const int copies = style.trail > 0 && p.mode != radar::Fixed ? 3 : 0;
    for (int i = copies; i >= 0; --i)
    {
        const float lag = (i / 3.f) * (std::min)(style.trail, p.period*.75f);
        if (lag > p.elapsed + offset) continue;
        float phase = float(head - lag/p.period);
        if (phase < 0) phase += 1.f;
        const float fraction = p.mode == radar::Sector ? .5f - std::abs(phase*2-1) :
                             p.mode == radar::Fixed ? 0.f : phase-.5f;
        const float opacity[] = {1.f,.32f,.15f,.055f};
        draw(i ? "trail" : "sweep", p.aperture*fraction, 1.f, opacity[i]);
    }
}
}}}
#endif
