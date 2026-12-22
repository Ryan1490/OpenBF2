// [CHOSEN, not recovered] See ModernMenuCards.h.
#include "ModernMenuCards.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>

namespace modernmenu {

using namespace dice::hfe;

namespace {

struct Kind
{
    const char* name;
    bool        heavy;                      // worth a place on the map
    const char* icon;                       // when the vehicle has none of its own
};
const Kind kKinds[] = {                     // the heaviest first, as one asks for them
    { "tank", true, "mini_Tank" }, { "apc", true, "mini_APC" }, { "antiair", true, "mini_AAVehicle" },
    { "attackHelicopter", true, "mini_attack_Heli" }, { "helicopter", true, "mini_Transport_Heli" }, { "jet", true, "mini_Jet" },
    { "artillery", true, "mini_artillery" }, { "jeep", false, "mini_jeep" }, { "boat", false, "mini_rib" } };
const std::size_t kKindCount = sizeof(kKinds) / sizeof(kKinds[0]);

std::size_t placeOf(const std::string& kind)
{
    std::size_t place = 0;
    while (place < kKindCount && kind != kKinds[place].name)
        ++place;
    return place;
}

struct Shown                                // how one vehicle is called and drawn
{
    std::string name, icon, kind;
};

Shown shownAs(const std::string& vehicle, const CardFiles& files)
{
    const mapinfo::Look look = mapinfo::lookOf(files.tweak(vehicle));
    Shown shown;
    shown.kind = mapinfo::kindOf(vehicle, look.kind);
    const std::size_t place = placeOf(shown.kind);
    if (place == kKindCount)
        return Shown();
    std::string icon = look.icon.empty() ? std::string() : files.picture(look.icon);
    if (icon.empty())
        icon = files.picture(std::string("Ingame/Vehicles/Icons/Minimap/") + kKinds[place].icon);
    shown.icon = icon;
    if (look.name.empty())
        shown.name = files.text("", "");            // the caller has a word for the kind
    else
    {
        const std::string key = "KILLMESSAGE_VEHICLE_";
        std::string plain = look.name.compare(0, key.size(), key) == 0 && look.name.size() > key.size() ? look.name.substr(key.size()) : look.name;
        plain[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(plain[0])));
        shown.name = files.text(look.name, files.text(key + look.name, files.text(key + mapinfo::lower(look.name), plain)));
    }
    return shown;
}

// "Porte_Avion" of "CPNAME_BI_32_Porte_Avion": what is before it names the level and the size.
std::string ownPart(const std::string& flag)
{
    std::size_t begin = 0, end;
    while ((end = flag.find('_', begin)) != std::string::npos && end + 1 < flag.size())
    {
        const std::string part = mapinfo::lower(flag.substr(begin, end - begin));
        if (part.size() > 3 && part != "cpname" && part.find_first_not_of("0123456789") != std::string::npos)
            break;
        begin = end + 1;
    }
    return flag.substr(begin);
}

} // anonymous namespace

MapCard cardOf(const std::string& mode, int size, const CardFiles& files, const mapinfo::Description& map, mapinfo::Plan& plan,
               std::vector<mapinfo::Leg>& legs)
{
    MapCard card;
    card.size = size;
    const std::string objects = mapinfo::withRuns("GameModes/" + mode + "/" + std::to_string(size) + "/GamePlayObjects.con", files.level);
    const std::string init = files.level("Init.con");
    plan = mapinfo::planOf(objects, files.level("Heightdata.con"), init + "\n" + objects);
    legs.clear();
    card.ranges = plan.ranges;

    const std::string tickets = files.game("GameLogicInit.con") + "\n" + init + "\n" + objects;
    for (int t = 0; t < 2; ++t)
    {
        card.team[t] = plan.team[t + 1];
        card.tickets[t] = mapinfo::ticketsOf(tickets, mode, size, t + 1);
        if (!card.team[t].empty())
            card.banner[t] = files.picture("Ingame/Flags/Icons/Hud/Score/" + card.team[t] + "/scoreBoard_Flag");
    }

    const bool framed = plan.size > 0.0 && plan.side > 0.0;
    const double west = plan.middle.x - plan.side / 2.0, north = plan.middle.z + plan.side / 2.0;
    if (framed)
    {
        card.metres = plan.side;
        card.zoom = plan.size / plan.side;
        card.left = -(west + plan.size / 2.0) / plan.side;
        card.top = -(plan.size / 2.0 - north) / plan.side;
        for (const mapinfo::Flag& flag : plan.flags)
        {
            CardFlag one;
            one.team = flag.team == 1 || flag.team == 2 ? flag.team : 0;
            one.base = flag.base && one.team != 0;
            one.name = files.text(flag.name, mapinfo::titleOf(ownPart(flag.name)));
            one.icon = files.picture("Ingame/Flags/Icons/Minimap/" + (one.team ? card.team[one.team - 1] : std::string("Neutral"))
                                     + (one.base ? "/miniMap_CPBase" : "/miniMap_CP"));
            one.x = (flag.x - west) / plan.side;
            one.y = (north - flag.z) / plan.side;
            const bool box = flag.box[0] > 0.0 && flag.box[1] > 0.0;
            for (int k = 0; k < 2; ++k)
            {
                one.reach[2 + k] = (box ? flag.box[k] : 2.0 * flag.radius) / plan.side;
                one.reach[k] = (k ? one.y - flag.centreZ / plan.side : one.x + flag.centreX / plan.side) - one.reach[2 + k] / 2.0;
            }
            one.told = flag;
            card.flags.push_back(one);
        }
        // Only a level that has an order tells one: in conquest every flag can be taken at any time.
        const std::map<std::string, std::vector<std::string> >::const_iterator route = map.routes.find(mapinfo::lower(mode));
        const mapinfo::Flag* before = 0;
        for (std::size_t i = 0; route != map.routes.end() && i < route->second.size(); ++i)
            for (const mapinfo::Flag& flag : plan.flags)
                if (mapinfo::lower(flag.name) == mapinfo::lower(route->second[i]))
                {
                    if (before)
                    {
                        const mapinfo::Leg leg = { { before->x, before->z }, { flag.x, flag.z },
                                                   before->team == flag.team && flag.team > 0 && flag.team < 3 ? flag.team : 0 };
                        legs.push_back(leg);
                    }
                    before = &flag;
                    break;
                }
    }

    std::map<std::string, Shown> known;
    int spawner = -1;                       // of the last picture on the map
    for (const mapinfo::Placed& placed : plan.placed)
    {
        const std::string vehicle = mapinfo::lower(placed.vehicle);
        if (std::find(map.noVehicles.begin(), map.noVehicles.end(), vehicle) != map.noVehicles.end())
            continue;
        if (!known.count(vehicle))
            known[vehicle] = shownAs(vehicle, files);
        const Shown& shown = known[vehicle];
        if (shown.kind.empty())
            continue;
        CardVehicle* same = 0;
        for (CardVehicle& one : card.vehicles)
            if (one.team == placed.team && one.name == shown.name && one.icon == shown.icon && one.kind == shown.kind
                && one.soonest == placed.soonest && one.latest == placed.latest && one.later == placed.later)
                same = &one;
        if (same)
            ++same->count;
        else
        {
            const CardVehicle one = { shown.name, shown.icon, shown.kind, placed.team, 1, placed.soonest, placed.latest, placed.later, std::vector<int>() };
            card.vehicles.push_back(one);
            same = &card.vehicles.back();
        }
        if (placed.flag >= 0 && std::find(same->flags.begin(), same->flags.end(), placed.flag) == same->flags.end())
            same->flags.push_back(placed.flag);
        if (framed && !shown.icon.empty())
        {
            const bool shared = placed.spawner == spawner;
            if (shared && card.spots.back().later)
                card.spots.back().team = 0;
            const CardSpot spot = { shown.icon, placed.team, (placed.x - west) / plan.side, (north - placed.z) / plan.side,
                                    static_cast<int>(same - &card.vehicles[0]), kKinds[placeOf(shown.kind)].heavy, placed.later, shared, placed.flag };
            card.spots.push_back(spot);
            spawner = placed.spawner;
        }
    }
    std::vector<int> order(card.vehicles.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&card](int first, int second) {
        const CardVehicle& a = card.vehicles[first];
        const CardVehicle& b = card.vehicles[second];
        return a.later != b.later ? b.later : placeOf(a.kind) != placeOf(b.kind) ? placeOf(a.kind) < placeOf(b.kind) : a.name != b.name ? a.name < b.name : a.soonest < b.soonest;
    });
    std::vector<CardVehicle> sorted;
    std::vector<int> place(order.size());
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        place[order[i]] = static_cast<int>(i);
        sorted.push_back(card.vehicles[order[i]]);
    }
    card.vehicles.swap(sorted);
    for (CardSpot& spot : card.spots)
        spot.vehicle = place[spot.vehicle];
    return card;
}

MapCard underRules(const MapCard& card, const dice::hfe::matchrules::Rules& rules)
{
    using namespace dice::hfe::matchrules;
    MapCard under = card;
    under.vehicles.clear();
    under.spots.clear();
    std::vector<int> place(card.vehicles.size(), -1);
    for (std::size_t i = 0; i < card.vehicles.size(); ++i)
    {
        CardVehicle one = card.vehicles[i];
        if (removes(rules[Vehicles], one.kind))
            continue;
        if (one.soonest > 0.0)
            one.soonest *= rules[VehicleDelay] / 100.0;
        if (one.latest > 0.0)
            one.latest *= rules[VehicleDelay] / 100.0;
        place[i] = static_cast<int>(under.vehicles.size());
        under.vehicles.push_back(one);
    }
    for (CardSpot spot : card.spots)
        if (spot.vehicle >= 0 && spot.vehicle < static_cast<int>(place.size()) && place[spot.vehicle] >= 0)
        {
            spot.vehicle = place[spot.vehicle];
            under.spots.push_back(spot);
        }
    return under;
}

dice::hfe::matchrules::Ground groundOf(const MapCard& card)
{
    dice::hfe::matchrules::Ground ground;
    ground.size = card.size;
    ground.flags = static_cast<int>(card.flags.size());
    for (const CardFlag& flag : card.flags)
        if (flag.team == 1 || flag.team == 2)
            ++ground.held[flag.team - 1];
    ground.metres = card.metres;
    ground.ranges = card.ranges;
    return ground;
}

} // namespace modernmenu
