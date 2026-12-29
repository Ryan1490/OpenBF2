// [CHOSEN, not recovered] docs/effects.md, "On the graphics card". Particles that only decorate: clods, splinters, sparks and embers by the thousand. The engine makes a few of them
// as it makes all particles; the graphics card adds the others, moves them, lets them strike what one sees and draws them. Direct3D 12 alone can; elsewhere the few stay what they
// are, ordinary ones.
#ifndef GEOM_CARDPARTICLES_H
#define GEOM_CARDPARTICLES_H

#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace dx9rend { struct EngineTexture; }
namespace geom {
namespace cardparticles {

enum { kSteps = 16, kColours = 16 };

// What one template asks for. The curves of 2005 are four numbers: of the third power of the age (0 to 1), of its second, of itself, and one alone.
struct Kind
{
    float pull, pullOver[4];            // metres a second squared, down when below 0
    float air, airOver[4];
    float wind;                         // how much of it
    float turbulence, eddy;
    float vortex, vortexRadius;
    bool  bounces, walled;              // off the ground and whatever one sees; the walls of the level stop it
    float normal, along, rest;
    float life;                         // the longest that one flies, seconds
    float moreSize, moreLight, moreSpin;
    float times;                        // how many come of each one that the engine makes, itself included
    bool  kept;                         // the engine goes on with its own: something follows where they land

    bool  solid;                        // hides what is behind it; otherwise it only adds light
    float sizes[kSteps], covers[kSteps], colours[kColours][3];
    float lit;                          // how much of the light of the level
    float stretch;                      // seconds of its way that it is long
    float pivot[2];
    dx9rend::EngineTexture* texture;
    float picture[4];                   // of the first one: left, top, width, height
    int   columns, pictures;
    float speed;                        // pictures a second
};

struct Made                             // by the engine, as the card has them
{
    float place[3], age;
    float speed[3], life;
    float angle, spin, larger, brighter;
    float ground, rested, picture, chance;          // chance: how many 64ths of its size it has; the card adds the chance, 0 to 1
};

// Whether the card takes them now. False as well where the player has switched it off (openbf2.effects.card 0).
bool ready();
void prepare();                         // its shaders as well: when a level loads, and not at the first explosion
bool& wanted();

// `kind` is only read when this template comes for the first time after forget(). `source`: where it stands now, `wind`: there.
bool knows(unsigned int id);
void begin(unsigned int id, const Kind& kind);
void take(unsigned int id, const Vec3& source, const Vec3& wind, const Made* made, unsigned int count, float share);     // `share` of what is added: less far away
void forget();                          // the mod has changed its lines: begin() is wanted again, and those in the air stay
void forgetAll();                       // another level

void pass(float seconds);
enum Part { Solid, Bright };
void draw(Part part);                   // of the view that the scene is drawn with; the first of a picture moves them as well
unsigned int alive();
bool solids();                          // some of them hide what is behind them
bool strikesWalls();                    // some of them bounce: they need the walls of the level (Geom/Lamps/LevelTree.h)

void releaseDeviceObjects();

} // namespace cardparticles

void releaseParticleLooks();            // of ParticleLook.inl, with the device

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_CARDPARTICLES_H
