// [CHOSEN, not recovered] docs/combat.md. The bar of the player's life in the HUD of any mod: what he has just lost of it stays for a moment in
// another colour. Bf2BarNode draws it wherever a mod shows "PlayerHealth"; Game/Combat says how much.
#ifndef MENU_HEALTHLOSS_H
#define MENU_HEALTHLOSS_H

namespace dice {
namespace hfe {
namespace hud {

struct HealthLoss
{
    const float* value = 0;                 // of HudVehicleInformation; what the bars of the HUD are bound to
    float        late = 0.0f;               // the bar ends there for the moment, 0 to 1
    bool         shows = false;
    float        colour[3] = { 1.0f, 0.32f, 0.26f };            // Combat.loss of the mod
    // Where the last one was drawn, 0 to 1 across the screen: what he has lost is written beside it.
    bool         known = false;
    float        left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
};

inline HealthLoss& healthLoss()
{
    static HealthLoss s_loss;
    return s_loss;
}

} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HEALTHLOSS_H
