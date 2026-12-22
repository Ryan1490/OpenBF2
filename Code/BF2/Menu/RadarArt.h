// [CHOSEN, not recovered] Ryan1490/OpenBF2#14. Handles are borrowed from Ref2System.
#pragma once
#if !DEDICATED
#include "../Game/Objects/GameLogicComp/AbilityRadarDisplay.h"
#include "../External/BFMeme/Quad.h"
#include "../External/BFMeme/System.h"
#include "../External/BFMeme/Effect.h"
#include <cstdio>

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
    if (it == art.textures.end()) return fallback;
    auto t = cache().load(system, it->second);
    return t ? t : fallback;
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
    return art.flash && mark.acquired >= 0 ? float((std::max)(0.,1.-(now-mark.acquired)/art.flash)) : 0.f;
}
inline float alpha(const radar::Art& art, const radar::Mark& mark, double now)
{
    if (!art.fade) return 1.f;
    const double duration = (std::min)(double(art.fade), mark.expires - mark.measured);
    return duration > 0 ? float((std::min)(1., (mark.expires-now)/duration)) : 1.f;
}

// A maximum of three trail copies. Sample phase locally, including sector reversals.
template<class Draw>
void sweep(const radar::Panel& p, const radar::Art& style, Draw draw)
{
    if (!p.active || p.mode == radar::Continuous) return;
    if (p.mode == radar::Pulse)
    {
        const float span = (std::min)(style.pulse,p.period);
        if (span > 0 && p.phase*p.period < span)
        {
            const float u = p.phase*p.period/span;
            draw("pulse", 0.f, u, 1.f-u);
        }
        return;
    }
    const int copies = style.trail > 0 && p.mode != radar::Fixed ? 3 : 0;
    for (int i = copies; i >= 0; --i)
    {
        const float lag = i * .25f * (std::min)(style.trail, p.period);
        if (lag > p.elapsed) continue;
        float phase = p.phase - lag/p.period;
        if (phase < 0) phase += 1.f;
        const float offset = p.mode == radar::Sector ? .5f - std::abs(phase*2-1) :
                             p.mode == radar::Fixed ? 0.f : phase-.5f;
        draw("sweep", p.aperture*offset, 1.f, i ? .28f/i : 1.f);
    }
}
}}}
#endif
