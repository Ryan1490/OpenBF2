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
const char kMini[] = "Ingame/Vehicles/Icons/Minimap/mini_", kMarks[] = "Ingame/Minimap/Icons/";
const Kind kKinds[] = {                     // the heaviest first, as one asks for them
    { "tank", true, "Tank" }, { "apc", true, "APC" }, { "antiair", true, "AAVehicle" },
    { "attackHelicopter", true, "attack_Heli" }, { "helicopter", true, "Transport_Heli" }, { "jet", true, "Jet" },
    { "jeep", false, "jeep" }, { "boat", false, "rib" },
    { "artillery", true, "icon_artillery" }, { "radar", true, "icon_radar" }, { "uav", true, "icon_UAV" }, { "asset", true, "" },
    { "aaGun", true, "stinger" }, { "atGun", true, "tow" }, { "mortar", true, "mortar" }, { "mg", true, "mg" } };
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
    CardSort    sort = Driven;
};

Shown shownAs(const std::string& vehicle, const CardFiles& files)
{
    const mapinfo::Look look = mapinfo::lookOf(files.tweak(vehicle));
    Shown shown;
    shown.kind = !look.asset.empty() ? look.asset : !look.gun.empty() ? look.gun : mapinfo::kindOf(vehicle, look.kind);
    // The artillery of BF2 is the commander's, also in a mod that does not say so.
    shown.sort = !look.asset.empty() || shown.kind == "artillery" ? Asset : !look.gun.empty() ? Gun : Driven;
    const std::size_t place = placeOf(shown.kind);
    if (place == kKindCount)
        return Shown();
    // The marks of the commander's own map are white and take the colour of a side; the icons of the objects are dark drawings. A mod whose
    // archives have no such marks gets those of the page: its objects often share one icon.
    const std::string mark = kKinds[place].icon, own = shown.sort == Asset ? look.assetIcon : look.icon;
    std::string icon = shown.sort == Asset && !mark.empty() ? files.picture(kMarks + mark) : std::string();
    if (icon.empty() && shown.sort == Asset && !mark.empty())
        icon = "page:/images/asset_" + shown.kind + ".png";
    if (icon.empty() && !own.empty())
        icon = files.picture(own);
    if (icon.empty())
        icon = files.picture(kMini + (shown.sort == Asset ? "artillery" : mark));
    shown.icon = icon;
    if (look.name.empty() || shown.sort == Asset)
        shown.name = files.text("", "");            // the caller has a word for the kind
    else
        shown.name = vehicleName(look.name, files.text);
    return shown;
}

CardRide rideFrom(const std::string& vehicle, const Shown& shown, int team)
{
    CardRide ride;
    ride.vehicle = vehicle;
    ride.name = shown.name;
    ride.icon = shown.icon;
    ride.kind = shown.sort == Driven ? shown.kind : std::string();
    ride.team = team;
    return ride;
}

// "32" and "SP32", the part of a flag's name that says for how many players its layout is.
bool saysSize(const std::string& part)
{
    const std::string rest = mapinfo::lower(part.substr(0, 2)) == "sp" ? part.substr(2) : part;
    return !rest.empty() && rest.find_first_not_of("0123456789") == std::string::npos;
}

// "Porte_Avion" of "CPNAME_BI_32_Porte_Avion", "NorthBase" of "16_WakeIsland_2007_CP_NorthBase": what is before it names the level and the size.
std::string ownPart(const std::string& flag)
{
    const std::size_t mark = mapinfo::lower(flag).find("_cp_");
    if (mark != std::string::npos && mark + 4 < flag.size())
        return flag.substr(mark + 4);
    std::size_t begin = 0, end;
    while ((end = flag.find('_', begin)) != std::string::npos && end + 1 < flag.size())
    {
        const std::string part = mapinfo::lower(flag.substr(begin, end - begin));
        if (part.size() > 3 && part != "cpname" && !saysSize(part))
            break;
        begin = end + 1;
    }
    return flag.substr(begin);
}

} // anonymous namespace

// The word for a flag. The layouts for a match against bots often ask for one that no text has, "CPNAME_DP_SP32_mainentrance". The same flag stands in
// another layout of the level, and the text of that one says it: "CPNAME_DP_32_mainentrance".
std::string flagName(const std::string& flag, const std::function<std::string(const std::string& key, const std::string& otherwise)>& text)
{
    std::string told = text(flag, "");
    for (std::size_t begin = 0, end; told.empty() && (end = flag.find('_', begin)) != std::string::npos; begin = end + 1)
        if (saysSize(flag.substr(begin, end - begin)))
            for (const char* const size : { "64", "32", "16", "SP16", "SP32", "SP64" })
                if (told.empty())
                    told = text(flag.substr(0, begin) + size + flag.substr(end), "");
    if (!told.empty())
        return told;
    told = mapinfo::titleOf(ownPart(flag));
    for (std::size_t i = told.size(); i-- > 1;)             // "NorthBase"
        if (told[i] >= 'A' && told[i] <= 'Z' && told[i - 1] >= 'a' && told[i - 1] <= 'z')
            told.insert(i, 1, ' ');
    return told;
}

std::string vehicleName(const std::string& told, const std::function<std::string(const std::string& key, const std::string& otherwise)>& text)
{
    if (told.empty())
        return std::string();
    const std::string key = "KILLMESSAGE_VEHICLE_";
    std::string plain = told.compare(0, key.size(), key) == 0 && told.size() > key.size() ? told.substr(key.size()) : told;
    plain[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(plain[0])));
    return text(told, text(key + told, text(key + mapinfo::lower(told), plain)));
}

std::string shortName(const std::string& name)
{
    if (name.size() <= 48)
        return name;
    const std::string::size_type space = name.rfind(' ', 40);
    std::string::size_type end = space == std::string::npos || space < 12 ? 40 : space;
    while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80)       // not within a letter
        --end;
    std::string part = name.substr(0, end);
    while (!part.empty() && std::string(" .,:;-").find(part.back()) != std::string::npos)
        part.pop_back();
    return part + "\xE2\x80\xA6";
}

CardRide rideOf(const std::string& vehicle, const CardFiles& files) { return rideFrom(vehicle, shownAs(mapinfo::lower(vehicle), files), 0); }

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
    card.defaults = matchrules::defaultsOf(files.game("AI/AIDefault.ai") + "\n" + init + "\n" + mapinfo::outsideRuns(objects, files.game) + "\n" + objects);
    if (card.defaults.bots < 0)
        card.defaults.bots = mode == "sp1" ? 16 : size;         // BFGame::getAISettingsFromGame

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
            one.name = flagName(flag.name, files.text);
            while (!one.name.empty() && static_cast<unsigned char>(one.name.back()) <= ' ')         // as some of the game's texts end
                one.name.pop_back();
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
        const auto told = std::find_if(card.rides.begin(), card.rides.end(), [&placed](const CardRide& one) { return command::drops::alike(one.vehicle, placed.vehicle); });
        if (told == card.rides.end() && shown.sort == Driven)
            card.rides.push_back(rideFrom(placed.vehicle, shown, placed.team));
        else if (told != card.rides.end() && !told->team)
            told->team = placed.team;
        // It belongs to its side as long as that has the flag.
        const mapinfo::Flag* const flag = placed.flag >= 0 && placed.flag < static_cast<int>(plan.flags.size()) ? &plan.flags[placed.flag] : 0;
        const bool held = !placed.later && placed.team && flag && !flag->base && (flag->only == 0 || flag->only != placed.team);
        CardVehicle* same = 0;
        for (CardVehicle& one : card.vehicles)
            if (one.team == placed.team && one.name == shown.name && one.icon == shown.icon && one.kind == shown.kind
                && one.soonest == placed.soonest && one.latest == placed.latest && one.later == placed.later && one.held == held)
                same = &one;
        if (same)
            ++same->count;
        else
        {
            const CardVehicle one = { shown.name, shown.icon, shown.kind, placed.team, 1, placed.soonest, placed.latest, placed.later,
                                      std::vector<int>(), shown.sort, held };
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
                                    static_cast<int>(same - &card.vehicles[0]), kKinds[placeOf(shown.kind)].heavy, placed.later, shared, placed.flag,
                                    shown.sort, held };
            card.spots.push_back(spot);
            spawner = placed.spawner;
        }
    }
    mapinfo::eachWords(mapinfo::withRuns("Init.con", files.level) + "\n" + objects, [&card](const std::string& what, const std::vector<std::string>& with) {
        std::string why;
        command::drops::line(card.drops, what, with, why);
    });
    for (int team = 1; team <= 2; ++team)
        for (const command::drops::Choice& one : card.drops.of(team))
            if (std::none_of(card.rides.begin(), card.rides.end(), [&one](const CardRide& ride) { return command::drops::alike(ride.vehicle, one.vehicle); }))
            {
                CardRide ride = rideOf(one.vehicle, files);
                ride.team = team;
                card.rides.push_back(ride);
            }
    std::stable_sort(card.rides.begin(), card.rides.end(), [](const CardRide& a, const CardRide& b) { return placeOf(a.kind) != placeOf(b.kind) ? placeOf(a.kind) < placeOf(b.kind) : a.name < b.name; });
    std::vector<int> order(card.vehicles.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&card](int first, int second) {
        const CardVehicle& a = card.vehicles[first];
        const CardVehicle& b = card.vehicles[second];
        return a.sort != b.sort ? a.sort < b.sort : a.later != b.later ? b.later : a.held != b.held ? b.held
             : placeOf(a.kind) != placeOf(b.kind) ? placeOf(a.kind) < placeOf(b.kind) : a.name != b.name ? a.name < b.name : a.soonest < b.soonest;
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

// Whether a compressed .dds is black everywhere. Mods have such icons for what their own map does not show; on the page they say nothing.
bool allBlack(const std::string& dds)
{
    const auto byte = [&](std::size_t at) { return static_cast<unsigned>(static_cast<unsigned char>(dds[at])); };
    if (dds.size() < 128 || dds.compare(0, 4, "DDS ") != 0)
        return false;
    const std::string kind = dds.substr(84, 4);
    const std::size_t block = kind == "DXT1" ? 8 : kind == "DXT3" || kind == "DXT5" ? 16 : 0;
    const std::size_t high = byte(12) | byte(13) << 8, wide = byte(16) | byte(17) << 8, size = (wide + 3) / 4 * ((high + 3) / 4) * block;
    if (size == 0 || dds.size() < 128 + size)
        return false;
    for (std::size_t at = 128 + block - 8; at < 128 + size; at += block)
        for (const std::size_t end : { at, at + 2 })        // the two colours that a block is mixed from
        {
            const unsigned colour = byte(end) | byte(end + 1) << 8;
            if ((colour >> 11) > 2 || (colour >> 5 & 63) > 4 || (colour & 31) > 2)
                return false;
        }
    return true;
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
        if (one.sort == Driven && removes(rules[Vehicles], one.kind))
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

void settle(std::vector<MapLabel>& labels, double wide, double high, double top)
{
    const double edge = 6.0, gap = 3.0, near = 0.01;
    std::vector<const MapLabel*> there;
    for (MapLabel& one : labels)
    {
        if (!one.seen || one.wide <= 0.0 || one.high <= 0.0)
            continue;
        one.x = std::max(edge, std::min(one.x, wide - edge - one.wide));
        one.y = std::max(top + edge, std::min(one.y, high - edge - one.high));
        for (const bool down : { true, false })
        {
            double y = one.y;
            bool moved = true;
            for (std::size_t step = 0; moved && step <= there.size(); ++step)
            {
                moved = false;
                for (const MapLabel* const other : there)
                    if (one.x + near < other->x + other->wide + gap && other->x + near < one.x + one.wide + gap && y + near < other->y + other->high + gap
                        && other->y + near < y + one.high + gap)
                    {
                        y = down ? other->y + other->high + gap : other->y - one.high - gap;
                        moved = true;
                    }
            }
            if (!moved && y >= top + edge - near && y + one.high <= high - edge + near)
            {
                one.y = y;
                break;
            }
        }
        there.push_back(&one);
    }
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
