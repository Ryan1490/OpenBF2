// [CHOSEN, not recovered] docs/camera-shake.md. How the view shakes by what a mod has written on its weapons, rounds and vehicles, and on who feels it.
// Numbers alone, without the engine: Code/Tests/shake_rules.cpp.
#ifndef GAME_FEEL_SHAKERULES_H
#define GAME_FEEL_SHAKERULES_H

#include "FeelWords.h"

#include <utility>

namespace dice {
namespace hfe {
namespace feel {

const float kPerPower = 0.085f;             // degrees for each point of power that is felt
const float kMost     = 14.0f;              // degrees, for all of it together

// ObjectTemplate.cameraShake.*: a weapon that is fired, a round or a vehicle that bursts.
struct Blow
{
    bool  active = true;
    float power  = 0.0f;
    float whole  = 0.0f, gone = 50.0f;      // metres
    float time   = 0.25f;                   // seconds
    float axes[3] = { 1.0f, 1.0f, 0.6f };   // roll, side, rise
    float wreck  = 1.0f;                    // of a vehicle: the share of the power that is left when its wreck bursts, too

    float burst(bool ofWreck) const { return ofWreck ? power * wreck : power; }

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);     // false: it counts for nothing
    std::string script() const;
};

// ObjectTemplate.vehicleShake.*: a vehicle that goes by.
struct Rumble
{
    bool  active = true;
    float power  = 0.0f;
    float whole  = 0.0f, gone = 50.0f;
    float slow   = 1.0f, fast = 12.0f;      // metres a second: from which on, and with all of its power
    float frequency = 10.0f;                // of the shaking, in a second

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};

// ObjectTemplate.cameraResponse.*: a soldier, a vehicle or one of its seats.
struct Response
{
    bool  active = true;
    float threshold = 0.0f, hitThreshold = 0.0f;                // of the power that arrives; hit: his own vehicle was struck
    float explosion = 1.0f, fire = 1.0f, vehicle = 1.0f;        // how much of the rest

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};
Response usual(bool open);                  // without the component; open: on foot, or in a seat without a roof

enum Source { OfBlast, OfShot, OfVehicle };

float part(float distance, float whole, float gone);            // 0 to 1
float arrives(float power, const Response& who, Source source, bool hit);
float degrees(float felt);                  // 0 to kMost

struct Angles { float roll = 0.0f, side = 0.0f, rise = 0.0f; };  // degrees; side: to the right, rise: upwards

// A wreck that is shot to pieces bursts once more in the next step or two, until it is taken away: ArmorGLComp::updateDestroy takes its life down and asks again. That one is not felt.
class OneBurst
{
public:
    bool again(const void* wreck, double now);  // true: this one has burst within the last second

private:
    std::vector<std::pair<const void*, double> > m_all;     // of the last second
};

class Shaker
{
public:
    // from: where it came from, to the right and ahead, together 1 at the most. later: seconds until it is felt.
    void add(float degrees, float time, const float axes[3], const float from[2], float later);
    void hum(float degrees, float frequency);                   // for this step
    void step(float seconds);
    void clear();
    bool still() const { return m_blows.empty() && m_hum == 0.0f; }
    const Angles& angles() const { return m_angles; }

private:
    struct One { float degrees, time, axes[3], from[2], at, phase[9]; };
    float chance();                         // of its own: the game's row of chances stays as it is

    std::vector<One> m_blows;
    Angles   m_angles;
    float    m_hum = 0.0f, m_wanted = 0.0f, m_frequency = 10.0f, m_turns = 0.0f;
    unsigned m_seed = 20050621u;
};

void   turn(float view[16], const Angles& by);                  // rows: right, up, ahead, where it stands
Angles zoomed(Angles angles, float now, float whole);           // fields of view: through a sight nothing gets further on the screen

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_SHAKERULES_H
