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

}}}} // namespace dice::hfe::ai::aixsettings
