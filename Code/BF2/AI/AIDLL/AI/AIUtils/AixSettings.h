#pragma once
// [CHOSEN, not recovered] AIX build: AI settings the mod tunes from ai\AIDefault.ai.
namespace dice { namespace hfe { namespace ai { namespace aixsettings {

// aiSettings.setVehicleSpawnWeight: a vehicle spawn group's weight in the bot spawn choice, as a
// fraction of its nearest control point's (0 = never, as retail; 1 = as much as the flag).
inline float& vehicleSpawnWeight()
{
    static float weight = 0.1f;
    return weight;
}

// aiSettings.setFlightSystem Legacy|Advanced: Advanced (default) flies bot helicopters with AixHeli.h,
// Legacy with the retail controls.
inline bool& advancedFlight()
{
    static bool advanced = true;
    return advanced;
}

// aiSettings.setHeliCruiseHeight <attack> <transport>: metres above the ground in transit, for a
// helicopter whose pilot has a weapon, and for the others; aiTemplatePlugIn.heliCruiseHeight overrides it.
inline float& heliCruiseAttack()
{
    static float height = 60.0f;
    return height;
}
inline float& heliCruiseTransport()
{
    static float height = 100.0f;
    return height;
}

// aiSettings.setHeliRetreatHealth <0..1>: health share under which a bot helicopter goes home to be
// repaired; aiTemplatePlugIn.heliRetreatHealth overrides it. 0 = never.
inline float& heliRetreatHealth()
{
    static float share = 0.35f;
    return share;
}

}}}} // namespace dice::hfe::ai::aixsettings
