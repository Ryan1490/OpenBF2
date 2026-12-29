// [CHOSEN, not recovered] See HudEvents.h. Who raises them: HudValues.cpp, from what the HUD knows of the player anyway.
#include "HudEvents.h"

#include <algorithm>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

char small(char letter) { return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + 32) : letter; }

struct Known
{
    const char* name;
    const char* about;
};
const Known kGame[] = {
    { "Spawned", "he comes into the game" },
    { "Died", "he is killed" },
    { "Hurt", "he loses health" },
    { "Healed", "he gets some back" },
    { "Hit", "he hits somebody" },
    { "Scored", "he gets points: ScoreGain" },
    { "KillMade", "he kills somebody of the other side: KillName" },
    { "Fired", "his weapon fires" },
    { "Emptied", "the last round of the magazine is gone" },
    { "ReloadBegan", "he begins to reload" },
    { "Reloaded", "the magazine is full again" },
    { "WeaponChanged", "he takes another weapon" },
    { "ZoomedIn", "he looks through the sight" },
    { "ZoomedOut", "and no longer" },
    { "VehicleEntered", "he gets into a vehicle" },
    { "VehicleLeft", "and out of it" },
    { "SeatChanged", "he takes another seat" },
    { "VehicleHurt", "his vehicle loses armour" },
    { "PartBroken", "a part of his vehicle breaks" },
    { "LockWarning", "somebody aims a missile at him" },
    { "FlagNear", "he comes to a flag" },
    { "FlagTaken", "his side has one more flag" },
    { "FlagLost", "his side has one less" },
    { "OrderGot", "there is an order for him" },
    { "SuppliesNear", "he comes to a box of ammunition or a medic" },
    { "SatelliteLost", "the satellite dish of his side serves it no longer" },
    { "SatelliteBack", "and again" },
    { "DroneLost", "what steers the drones of his side serves it no longer" },
    { "DroneBack", "and again" },
    { "GunsLost", "the artillery of his side serves it no longer" },
    { "GunsBack", "and again" },
    { "MissileBegan", "a missile follows his vehicle" },
    { "MissileGone", "and no longer" },
    { "VisionChanged", "he sees by another way now: VisionMode" },
    { "MarkSet", "a mate points at something" },
    { "PageTurned", "the player has turned to another page of the HUD" },
    { "AlertBegan", "another warning of addAlert is shown" },
    { "JamBegan", "a jammer of the other side begins to disturb him" },
    { "JamEnded", "and no longer" },
    { "RoundBegan", "the round begins" },
    { "RoundEnded", "it is over" },
};

} // anonymous namespace

Events::Events()
{
    for (const Known& one : kGame)
    {
        m_all.emplace_back(new Event);
        m_all.back()->name = one.name;
        m_all.back()->about = one.about;
    }
}

// Asked for in each picture: nothing is copied for it.
Event* Events::find(const std::string& name)
{
    for (const std::unique_ptr<Event>& one : m_all)
        if (one->name.size() == name.size() && std::equal(name.begin(), name.end(), one->name.begin(), [](char a, char b) { return small(a) == small(b); }))
            return one.get();
    return nullptr;
}

Event& Events::make(const std::string& name)
{
    if (Event* const there = find(name))
        return *there;
    m_all.emplace_back(new Event);
    m_all.back()->name = name;
    m_all.back()->ofMod = true;
    return *m_all.back();
}

bool Events::raise(const std::string& name, double now)
{
    Event* const event = find(name);
    if (!event)
        return false;
    event->last = now;
    ++event->count;
    return true;
}

void Events::forget()
{
    for (const std::unique_ptr<Event>& one : m_all)
        one->last = -1.0;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice
