// [CHOSEN, not recovered] docs/hud-extended.md, "When he is hit". What a blow does to the HUD: which effect the mod has chosen for which kind of blow, how strong it is
// after what it has cost, and from which side it came. No engine here: Code/Tests/hud_hits.cpp; HudExtended.cpp notes the blows, and HudOverlay.cpp draws.
#ifndef MENU_HUDEXTENDED_HUDHITS_H
#define MENU_HUDEXTENDED_HUDHITS_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

enum class Hit { Any, Bullet, Burst, Explosion, Head, Fall, Vehicle, Count };
enum class Blow { Shake, Kick, Drop, Glitch, Split, Ghost, Flicker, Dark, Edge, Side, Crack, Spark, Blur, Grey, Heat, White, Count };

bool        hitNamed(const std::string& name, Hit& out);
bool        blowNamed(const std::string& name, Blow& out);
const char* hitName(Hit hit);
std::string hitNames();
std::string blowNames();

// How long each goes on when its line does not say.
double usualSeconds(Blow blow);

class Blows
{
public:
    // What a line of the mod says. The last one counts.
    void set(Hit hit, Blow blow, double strength, double seconds);
    void forget();                                          // the lines too
    void calm() { m_now.clear(); m_bullets.clear(); }       // only what goes on
    bool any() const { return !m_rules.empty(); }
    bool has(Blow blow) const;

    // He is hit. `lost`: the part of his life that it has cost, 0 to 1. `side`: from where, in degrees clockwise from where he looks; `sided` false: from nowhere.
    // Three bullets within a second are a burst, for what the mod has said of one.
    // `yaw`: where he looked then, for who draws it.
    void note(Hit hit, double lost, bool sided, double side, double now, double yaw = 0.0);

    // How strong this is now, 0 to 1 times what the line says.
    double level(Blow blow, double now) const;
    // Where all of the HUD is pushed, in units.
    void   push(double now, double& x, double& y) const;
    // Each blow that has this effect and still goes on, for what is drawn on its own.
    struct Seen { double strength, gone, seconds, side; bool sided; int which; double yaw; };
    std::vector<Seen> seen(Blow blow, double now) const;

private:
    struct Rule { Hit hit; Blow blow; double strength, seconds; };
    struct Now { Blow blow; double strength, seconds, began, side; bool sided; int which; double yaw; };
    std::vector<Rule>   m_rules;
    std::vector<Now>    m_now;
    std::vector<double> m_bullets;                          // when the last ones came
    int                 m_count = 0;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDHITS_H
