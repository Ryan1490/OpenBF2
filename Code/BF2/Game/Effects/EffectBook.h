// [CHOSEN, not recovered] docs/effects.md. Every line that an effect of a mod may have, those of 2005 and those that OpenBF2 adds: of what it is, what it wants, what it does and
// which renderer draws it. The files of a mod, the manual and the effects of the editor all go by this one list. No engine here: Code/Tests/effect_book.cpp.
#ifndef GAME_EFFECTS_EFFECTBOOK_H
#define GAME_EFFECTS_EFFECTBOOK_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace effects {

enum class Wants
{
    Number, Whole, Flag,        // 1.5; 3; 0 or 1
    Place,                      // x/y/z
    Graph,                      // a/b/c/d: a t^3 + b t^2 + c t + d over the life of a particle, 0 to 1
    Pair,                       // a/b
    Spread,                     // CRD_UNIFORM/from/to/mirrored
    Span,                       // a number or a spread
    Colour,                     // red/green/blue, 1 is full; more shines
    Picture, Effect, Thing, Sound, Words,       // a texture, an effect, a template, a sound, anything
    One                         // of `choices`
};

struct Argument
{
    std::string              name;
    Wants                    wants = Wants::Number;
    std::vector<std::string> choices;
    bool                     optional = false;
    bool                     more = false;      // it may come again
    bool                     bounded = false;
    double                   least = 0.0, most = 0.0;
};

enum Of                                         // a bit each
{
    Sprite = 1, Flat = 2, Trail = 4, Mesh = 8, Sources = 16,        // SpriteParticleSystem, NonScreenAlignedParticleSystem, TrailSystem, MeshParticleSystem, ParticleSystemEmitter
    Bundle = 32, Light = 64, Mark = 128, Weapon = 256, Round = 512, // EffectBundle and its kin, LightSource, Decal, GenericFireArm, GenericProjectile
    ItsTracer = 1024,                                               // Particle: what a round names as its tracerTemplate
    Any = Sprite | Flat | Trail | Mesh | Sources
};

enum DrawnBy { Direct3D9 = 1, Direct3D12 = 2, Both = 3 };

struct Line
{
    std::string           name;                 // after "ObjectTemplate."
    unsigned              of = 0;               // Of
    std::string           group;                // birth, motion, look, chain, whole, light, seen; file: nothing that one sees
    std::vector<Argument> arguments;
    std::string           first;                // as it is without the line
    std::string           unit;                 // s, m, m/s, degrees, a second; empty
    unsigned              drawnBy = Both;       // DrawnBy
    bool                  ours = false;         // not in the game of 2005, which passes over it
    bool                  adds = false;         // another one stands beside the last and does not take its place
    std::string           about;

    std::string form() const;                   // "fx.burst seconds count"
};

const std::vector<Line>& lines();
const Line*              line(const std::string& name, unsigned of = ~0u);      // in any case of its letters
unsigned                 kindOf(const std::string& className);                  // "SpriteParticleSystem" is Sprite; 0: no part of an effect
std::string              nearest(const std::string& name);                      // the line that is probably meant, or none

bool number(const std::string& word, double& out);                              // whatever the language of the system
bool numbers(const std::string& word, std::vector<double>& out);                // 1/2/3
// Whether these words can be read as what the line wants. False: `complaint` says which cannot.
bool fits(const Line& line, const std::vector<std::string>& words, std::string& complaint);

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTBOOK_H
