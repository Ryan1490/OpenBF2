// [CHOSEN, not recovered] docs/effects.md. The fx. lines that the files of a mod have said, by template, and which effect stands in for which. No engine here: Code/Tests/effect_book.cpp.
#ifndef GAME_EFFECTS_EFFECTSTORE_H
#define GAME_EFFECTS_EFFECTSTORE_H

#include "../../RendMisc/EffectLines.h"

#include <list>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace effects {

// What a weapon plays, and when.
struct Moment
{
    enum When { Fire, Hot, On, Always };        // the last two: AccessoryTemplate.effect alone, docs/accessories.md
    When        when;
    std::string effect;
    bool        placed;                         // `at` is said; else where its muzzle effect is
    float       at[3];
};
struct Habits
{
    std::vector<Moment> moments;
    int                 shots = 25;             // in a row, and its barrel is hot
    float               cools = 8.0f;           // seconds
};

struct Marked { std::string decal; float times; };                              // fx.mark
struct Hides                                                                    // fx.hides
{
    enum How { Never, Times, Ball };
    How   how;
    float times;                                // as much as its particles say
    float metres, thick, thins;                 // of a ball: how far it reaches, seconds that it hides, seconds until it is gone
};
struct Dust                                                                     // fx.cloud, fx.cloudColor: dust that an explosion throws up
{
    float cubic = 0.0f;                         // metres; 0: none
    float grows = 0.7f, thick = 1.2f, thins = 6.0f;                             // seconds
    float heat = 0.1f;
    float colour[3] = { 0.76f, 0.68f, 0.56f }, ground = 0.35f;
};
struct Tracer                                                                   // the lines tracer. of a round, or of the tracerTemplate that rounds name
{
    enum { Effect = 1, From = 2, Burn = 4, Ricochet = 8, Color = 16, Width = 32, Length = 64, Halo = 128, Light = 256, Flicker = 512, Glance = 1024, Smoke = 2048, Glow = 4096 };
    unsigned    said = 0;                                                       // which of them the mod has
    std::string effect;
    float       visibleFrom = 0.0f, burns = 0.0f;                               // metres, seconds; 0: from the muzzle, to the end
    std::string ricochet;
    float       chance = 0.0f, angle = 20.0f;                                   // degrees
    float       colour[3] = { 1.0f, 0.55f, 0.2f }, bright = 1.0f;               // tracer.color: it is a line of light
    float       width = 7.0f, length = 0.02f;                                   // centimetres, seconds of its way
    float       halo = 13.0f, haloBright = 0.8f;                                 // times as wide
    float       glow = 1.0f, glowSize = 1.0f;
    float       light = 0.0f, lightBright = 1.0f, flicker = 0.15f;              // `light`: metres
    float       smoke = 0.0f, smokeCovers = 0.4f, smokeWide = 0.35f;           // seconds, share, metres in the end
    float       glances = 0.0f, glanceAngle = 20.0f, glanceSpeed = 0.4f, glanceLasts = 0.9f;

    bool shines() const { return (said & Color) != 0; }
    void sized(float modifier);                                                 // by tracerSizeModifier of its round
    void addFrom(const Tracer& other);                                          // the lines that only that one has
};

class Store
{
public:
    // `name`: the line after "ObjectTemplate.". False: it counts for nothing, `complaint` says why.
    bool say(const std::string& thing, unsigned of, const std::string& name, const std::vector<std::string>& words, std::string& complaint);
    void forget(const std::string& thing);              // before its lines are read once more: those that add would come twice
    void clear();

    const EffectLines* lines(const std::string& thing) const;
    unsigned           version() const { return m_version; }
    std::size_t        count() const { return m_said.size(); }
    std::string        script(const std::string& thing) const;      // its lines, as a file has them
    float              scale(const std::string& effect) const;      // fx.scale
    const Marked*      mark(const std::string& effect) const;                   // 0: it leaves none
    const Hides*       hides(const std::string& effect) const;                  // 0: what its particles say
    const Dust*        dust(const std::string& effect) const;                   // 0: none
    bool               anyDust() const { return !m_dusts.empty(); }
    const Tracer*      tracer(const std::string& round) const;                  // 0: as it was in 2005
    bool               anyCarried() const { return m_carried; }                 // some sprite asks about what carries it: fx.beam, fx.fromRay, fx.drive by the game
    bool               anyHeat() const { return m_heat; }                       // some sprite goes by the heat of a barrel
    // fx.play and fx.heat of a weapon; those of openbf2.effects.barrel for one that has none; 0: neither.
    const Habits*      habits(const std::string& weapon) const;
    void               everyBarrel(const std::string& effect, int shots, float cools);

    // openbf2.effects.replace <old> <new> [meshes]. False: it would go round in a circle. `meshes`: the parts of the old one that are models fly all the same.
    bool               replace(const std::string& old, const std::string& with, bool meshes, std::string& complaint);
    const std::string* insteadOf(const std::string& effect, bool* meshes = 0) const;    // 0: itself
    // openbf2.effects.replace <that of a round>+<that of the ground> <new>: one for the two that begin where it explodes. 0: the mod has none for them.
    const std::string* insteadOfBoth(const std::string& round, const std::string& ground, bool* meshes = 0) const;
    bool               anyPair() const { return m_pairs; }

private:
    struct Said { EffectLines lines; std::list<std::string> names; std::vector<std::string> text; };
    struct Other { std::string name; bool meshes; };

    std::map<std::string, Said>        m_said;
    std::map<std::string, float>       m_scales;
    std::map<std::string, Habits>      m_habits;
    std::map<std::string, Marked>      m_marks;
    std::map<std::string, Hides>       m_hides;
    std::map<std::string, Dust>        m_dusts;
    std::map<std::string, Tracer>      m_tracers;
    bool                               m_carried = false, m_heat = false, m_pairs = false;
    Habits                             m_everyBarrel;
    std::map<std::string, Other>       m_instead;
    unsigned                           m_version = 1;
};

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTSTORE_H
