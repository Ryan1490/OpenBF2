// [CHOSEN, not recovered] docs/hud-extended.md. How a value of a HUD part gets from one to the next, and animations of keys. No engine here:
// Code/Tests/hud_extended.cpp; the timeline of the editor works with the same.
#ifndef MENU_HUDEXTENDED_HUDANIMATION_H
#define MENU_HUDEXTENDED_HUDANIMATION_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

enum class Curve { Linear, In, Out, InOut, Back, Bounce, Elastic, Steps, Count };
double      curved(Curve curve, double part);               // 0 to 1; Back and Elastic go beyond on their way
const char* curveName(Curve curve);
bool        curveNamed(const std::string& name, Curve& out);

// What can be set, eased and moved.
enum class Property { X, Y, Width, Height, OffsetX, OffsetY, Scale, ScaleX, ScaleY, Rotation, Alpha, Red, Green, Blue, Reveal, Shine, Draw, Color, Value, Picture, Count };
const char* propertyName(Property property);
bool        propertyNamed(const std::string& name, Property& out);
bool        inAnimations(Property property);                // from OffsetX to Draw
double      neutral(Property property);                     // what leaves a part as it is

// A value that glides to each new one.
class Ease
{
public:
    void   set(double seconds, Curve curve, double delay);
    double follow(double target, double now);               // where it is; the first time, there
    void   forget() { m_known = false; }

private:
    double m_seconds = 0.0, m_delay = 0.0, m_from = 0.0, m_to = 0.0, m_since = 0.0;
    Curve  m_curve = Curve::Out;
    bool   m_known = false;
};

struct Key
{
    Property property = Property::Scale;
    double   time = 0.0, value = 1.0;
    Curve    curve = Curve::Linear;                         // from the key before to this one
};

struct Stop                                                 // of a way that a part goes along, in a smooth line from one to the next
{
    double time = 0.0, x = 0.0, y = 0.0;
};

struct SoundKey
{
    double      time = 0.0;
    std::string sound;
};

enum class Repeat { Once, Loop, Swing };                    // Swing: there and back

struct Animation
{
    std::string           name;
    double                seconds = 0.25;
    Repeat                repeat = Repeat::Once;
    std::vector<Key>      keys;                             // in the order of their times, for each property
    std::vector<SoundKey> sounds;
    std::vector<Stop>     way;
    bool                  turns = false;                    // it looks where it goes

    void add(const Key& key);
    void add(const SoundKey& sound);
    void add(const Stop& stop);
    bool along(double time, double& x, double& y, double& degrees) const;    // false: it has no way
    bool has(Property property) const;
    double at(Property property, double time) const;        // within `seconds`; neutral where it says nothing
    double folded(double gone, bool& over) const;           // seconds since it began, to a time within it
};

// What moves a part: all that is under way at once.
struct Pose
{
    double offsetX = 0.0, offsetY = 0.0, scaleX = 1.0, scaleY = 1.0, rotation = 0.0, alpha = 1.0, red = 1.0, green = 1.0, blue = 1.0;
    double reveal = 1.0, shine = 0.0, draw = 1.0;            // how much of it is uncovered; where a gleam is on it, 0 and 1: beside it; how much of a line is drawn

    void join(const Animation& animation, double time);
    bool still() const;
};

// One animation on one part.
class Player
{
public:
    explicit Player(const Animation* animation = nullptr) : m_animation(animation) {}
    void start(double now);
    void stop() { m_began = -1.0; }
    bool running() const { return m_began >= 0.0; }
    // Joins it to the pose; false: it has ended. `sounds`: those whose moment has come since the last time.
    bool play(double now, Pose& pose, std::vector<std::string>& sounds);
    const Animation* animation() const { return m_animation; }

private:
    const Animation* m_animation;
    double           m_began = -1.0, m_last = 0.0;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDANIMATION_H
