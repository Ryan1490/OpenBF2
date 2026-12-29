// [CHOSEN, not recovered] See ModernMenuCards.h.
#include "ModernMenuCards.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>

namespace modernmenu {

using namespace dice::hfe;
using dice::hfe::pages::contents;

namespace {

// The heaviest first, as one asks for them; and what each looks like: contents.con. A mod can have kinds of its own.
std::size_t placeOf(const std::string& kind)
{
    const std::vector<std::string>& kinds = contents().list("vehicles");
    return static_cast<std::size_t>(std::find(kinds.begin(), kinds.end(), kind) - kinds.begin());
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
    if (!contents().lists("vehicles", shown.kind))
        return Shown();
    // The marks of the commander's own map are white and take the colour of a side; the icons of the objects are dark drawings. A mod whose
    // archives have no such marks gets those of the page: its objects often share one icon.
    const std::string mark = contents().word("vehicle." + shown.kind + ".icon"), own = shown.sort == Asset ? look.assetIcon : look.icon;
    std::string icon = shown.sort == Asset && !mark.empty() ? files.picture(contents().word("map.assetIcons") + mark) : std::string();
    if (icon.empty() && shown.sort == Asset && !mark.empty())
        icon = "page:/images/asset_" + shown.kind + ".png";
    if (icon.empty() && !own.empty())
        icon = files.picture(own);
    if (icon.empty())
        icon = files.picture(contents().word("map.rideIcons") + (shown.sort == Asset ? "artillery" : mark));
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

} // anonymous namespace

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

void weigh(MapCard& card)
{
    std::vector<double> worth, heavy;
    double all = 0.0, tanks = 0.0;
    for (std::size_t i = 0; i < card.flags.size(); ++i)
    {
        int counts[3] = { 0, 0, 0 };
        for (const CardSpot& spot : card.spots)
            if (spot.flag == static_cast<int>(i) && spot.sort == Driven && spot.heavy && spot.team >= 0 && spot.team < 3)
                ++counts[spot.team];
        worth.push_back(std::max(0, std::max(card.flags[i].told.value[0], card.flags[i].told.value[1])));
        heavy.push_back(counts[0] + std::max(counts[1], counts[2]));        // whoever holds it gets those of his side
        all += worth.back();
        tanks += heavy.back();
    }
    const double count = static_cast<double>(std::max<std::size_t>(1, card.flags.size()));
    for (std::size_t i = 0; i < card.flags.size(); ++i)
    {
        CardFlag& one = card.flags[i];
        int points = one.base ? 1 : 0;
        if (all > 0.0)
            points += worth[i] > 1.12 * all / count ? 1 : worth[i] < 0.88 * all / count ? -1 : 0;
        if (tanks > 0.0)
            points += heavy[i] >= 2.0 && heavy[i] > 1.4 * tanks / count ? 1 : heavy[i] < 1.0 ? -1 : 0;
        one.weight = points > 0 ? 2 : points < 0 ? 0 : 1;
        one.share = all > 0.0 ? worth[i] / all : 0.0;
    }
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
    mapinfo::armiesOf(plan, init + "\n" + objects, files.game);
    legs.clear();
    const std::string outside = mapinfo::outsideRuns(objects, files.game);
    card.ranges = plan.ranges || mapinfo::planOf(outside, "", "").ranges;
    card.defaults = matchrules::defaultsOf(mapinfo::withRuns("OpenBF2/openbf2.con", files.game) + "\n" + mapinfo::withRuns("openbf2.con", files.game) + "\n"
                                           + mapinfo::withRuns("GameLogicInit.con", files.game) + "\n" + mapinfo::withRuns("OpenBF2/GameLogic.con", files.game) + "\n"
                                           + mapinfo::withRuns("AI/AIDefault.ai", files.game) + "\n" + mapinfo::withRuns("OpenBF2/Bots.ai", files.game) + "\n"
                                           + files.level("openbf2_weather.con") + "\n" + init + "\n" + outside + "\n" + objects);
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
                                    static_cast<int>(same - &card.vehicles[0]), contents().lists("map.heavy", shown.kind), placed.later, shared, placed.flag,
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
    weigh(card);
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

void settle(std::vector<MapLabel>& labels, double wide, double high, double top, const std::vector<MapLabel>& fixed)
{
    const double edge = 6.0, gap = 3.0, near = 0.01;
    std::vector<const MapLabel*> there;
    for (MapLabel& one : labels)
    {
        if (!one.seen || one.wide <= 0.0 || one.high <= 0.0)
            continue;
        one.x = std::max(edge, std::min(one.x, wide - edge - one.wide));
        one.y = std::max(top + edge, std::min(one.y, high - edge - one.high));
        const double wished = one.y, reach = 4.0 * one.high;
        double best = -1.0;
        for (const bool flags : { true, false })
        {
            for (const bool down : { true, false })
            {
                double y = wished;
                bool moved = true;
                const auto past = [&](const MapLabel& other) {
                    if (one.x + near >= other.x + other.wide + gap || other.x + near >= one.x + one.wide + gap || y + near >= other.y + other.high + gap || other.y + near >= y + one.high + gap)
                        return;
                    y = down ? other.y + other.high + gap : other.y - one.high - gap;
                    moved = true;
                };
                for (std::size_t step = 0; moved && step <= there.size() + fixed.size(); ++step)
                {
                    moved = false;
                    for (const MapLabel* const other : there)
                        past(*other);
                    if (flags)
                        for (const MapLabel& other : fixed)
                            past(other);
                }
                const double by = std::fabs(y - wished);
                if (moved || y < top + edge - near || y + one.high > high - edge + near || (flags && by > reach) || (best >= 0.0 && by > best - near))
                    continue;
                best = by;
                one.y = y;
            }
            if (best >= 0.0)
                break;
        }
        there.push_back(&one);
    }
}

void MapMotion::heads(const double* where, double clock, double far, double most)
{
    if (where[0] == to[0] && where[1] == to[1] && where[2] == to[2] && std::fabs(std::remainder(where[3] - to[3], 360.0)) < 0.05)
        return;
    const bool leaps = std::hypot(now[0] - where[0], now[1] - where[1]) > far;
    // Any shorter, and it would go and stand still by turns.
    lasts = std::max(0.05, std::min(most, clock - at));
    // It sets out from where the last picture had it, and from then: whose place is new with every picture would else set out anew each time and never get anywhere.
    at = std::max(at, std::min(clock, drawn));
    const double turn = now[3] + std::remainder(where[3] - now[3], 360.0);          // the short way round
    std::copy(where, where + 3, to);
    to[3] = turn;
    std::copy(leaps ? to : now, (leaps ? to : now) + 4, from);
    if (leaps)
        std::copy(to, to + 4, now);
}

void MapMotion::goes(double clock)
{
    const double part = std::max(0.0, std::min(1.0, (clock - at) / lasts));
    for (int i = 0; i < 4; ++i)
        now[i] = part >= 1.0 ? to[i] : from[i] + (to[i] - from[i]) * part;
    drawn = clock;
}

void spread(std::vector<MapDisc>& discs, const std::vector<MapDisc>& fixed, const std::vector<MapLabel>& boxes)
{
    // `across`, `down`: from the one to the other. The closer they are the more they are taken to be side by side: two in one boat do not go round each other when it turns.
    const auto push = [](double& across, double& down, double apart, double sideways, double below) {
        const double far = std::sqrt(across * across + down * down);
        if (far >= apart)
            return false;
        const double same = 1.0 - far / apart, x = across + sideways * same * apart, y = down + below * same * apart, length = std::sqrt(x * x + y * y);
        const double unit[2] = { length > 1.0e-6 ? x / length : 1.0, length > 1.0e-6 ? y / length : 0.0 };
        const double by = std::max(0.0, apart - (across * unit[0] + down * unit[1]));
        across = unit[0] * by;
        down = unit[1] * by;
        return by > 0.05;
    };
    for (int round = 0; round < 24; ++round)
    {
        bool moved = false;
        for (std::size_t i = 0; i < discs.size(); ++i)
            for (std::size_t k = i + 1; k < discs.size(); ++k)
            {
                double across = discs[k].x - discs[i].x, down = discs[k].y - discs[i].y;
                if (!push(across, down, 0.5 * (discs[i].size + discs[k].size), 0.5, 0.0))
                    continue;
                discs[i].x -= 0.5 * across;
                discs[i].y -= 0.5 * down;
                discs[k].x += 0.5 * across;
                discs[k].y += 0.5 * down;
                moved = true;
            }
        // Of a flag its rim may be covered. What is written about it stands to the right of it and above.
        for (MapDisc& one : discs)
            for (const MapDisc& flag : fixed)
            {
                double across = one.x - flag.x, down = one.y - flag.y;
                if (!push(across, down, 0.4 * (one.size + flag.size), -0.3, 0.5))
                    continue;
                one.x += across;
                one.y += down;
                moved = true;
            }
        for (MapDisc& one : discs)
            for (const MapLabel& box : boxes)
            {
                const double half = 0.5 * one.size, x = std::max(box.x, std::min(one.x, box.x + box.wide)), y = std::max(box.y, std::min(one.y, box.y + box.high));
                const double across = one.x - x, down = one.y - y, far = std::sqrt(across * across + down * down);
                if (far >= half - 0.05 || box.wide <= 0.0)
                    continue;
                if (far > 1.0e-6)
                {
                    one.x = x + across / far * half;
                    one.y = y + down / far * half;
                }
                else                            // in the middle of the words: below them, or above where that is nearer
                    one.y = box.y + 0.5 * box.high <= one.y ? box.y + box.high + half : box.y - half;
                moved = true;
            }
        if (!moved)
            break;
    }
}

void keepRoom(const std::vector<MapDisc>& discs, std::vector<MapAside>& asides, double seconds, const std::vector<MapDisc>& fixed, const std::vector<MapLabel>& boxes)
{
    asides.resize(discs.size());
    std::vector<MapDisc> best = discs, held = discs;
    const double back = std::exp(-std::max(0.0, seconds) / 0.25), part = 1.0 - std::exp(-std::max(0.0, seconds) / 0.09);
    for (std::size_t i = 0; i < held.size(); ++i)           // it wants to be where he is, and what is in the way keeps it off
    {
        held[i].x += asides[i].x * back;
        held[i].y += asides[i].y * back;
    }
    spread(best, fixed, boxes);
    spread(held, fixed, boxes);
    for (std::size_t i = 0; i < discs.size(); ++i)
    {
        const auto off = [&](const MapDisc& one) { return std::hypot(one.x - discs[i].x, one.y - discs[i].y); };
        const MapDisc& goes = off(held[i]) > off(best[i]) + 0.8 * discs[i].size ? best[i] : held[i];
        const double x = (goes.x - discs[i].x - asides[i].x) * part, y = (goes.y - discs[i].y - asides[i].y) * part, step = std::hypot(x, y);
        const double most = 7.0 * discs[i].size * std::max(0.0, seconds), less = step > most ? most / step : 1.0;            // one can see it go across
        asides[i].x += x * less;
        asides[i].y += y * less;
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
