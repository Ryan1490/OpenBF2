// [CHOSEN, not recovered] See ModernMenuCard.h and docs/modern-menu.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuCard.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {
namespace {

const double kMostZoom = 6.0;

Rml::String part(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f%%", value * 100.0);
    return text;
}

Rml::String image(const std::string& file, const char* fit)
{
    return file.empty() ? Rml::String("none") : "image( \"" + file + "\" " + fit + " center center )";
}

// "50 s", "6 min", "50 to 70 s", "120 to 260 s", "2 to 5 min"
std::string delayOf(double soonest, double latest, const std::string& to)
{
    if (soonest < 0.0 && latest < 0.0)
        return std::string();
    const int from = static_cast<int>(std::max(0.0, soonest) + 0.5), until = static_cast<int>(std::max(soonest, latest) + 0.5);
    const bool minutes = until >= 120 && from % 60 == 0 && until % 60 == 0;
    const int each = minutes ? 60 : 1;
    const std::string last = std::to_string(until / each) + (minutes ? " min" : " s");
    return from == until ? last : std::to_string(from / each) + " " + to + " " + last;
}

// Where the pointer is on the element that listens, 0 to 1.
bool pointed(Rml::Event& event, double& x, double& y)
{
    Rml::Element* const frame = event.GetCurrentElement();
    const Rml::Vector2f size = frame ? frame->GetBox().GetSize() : Rml::Vector2f();
    if (size.x <= 0.0f || size.y <= 0.0f)
        return false;
    const Rml::Vector2f corner = frame->GetAbsoluteOffset(Rml::BoxArea::Content);
    x = (event.GetParameter<float>("mouse_x", 0.0f) - corner.x) / size.x;
    y = (event.GetParameter<float>("mouse_y", 0.0f) - corner.y) / size.y;
    return true;
}

} // anonymous namespace

void Card::bind(Rml::DataModelConstructor& model)
{
    if (auto flag = model.RegisterStruct<ShownFlag>())
    {
        flag.RegisterMember("name", &ShownFlag::name);
        flag.RegisterMember("icon", &ShownFlag::icon);
        flag.RegisterMember("left", &ShownFlag::left);
        flag.RegisterMember("top", &ShownFlag::top);
        flag.RegisterMember("team", &ShownFlag::team);
        flag.RegisterMember("vehicle", &ShownFlag::vehicle);
        flag.RegisterMember("heavy", &ShownFlag::heavy);
        flag.RegisterMember("lit", &ShownFlag::lit);
        flag.RegisterMember("later", &ShownFlag::later);
        flag.RegisterMember("reachAcross", &ShownFlag::reachAcross);
        flag.RegisterMember("reachAlong", &ShownFlag::reachAlong);
        flag.RegisterMember("turn", &ShownFlag::turn);
        flag.RegisterMember("box", &ShownFlag::box);
        flag.RegisterMember("reachLeft", &ShownFlag::reachLeft);
        flag.RegisterMember("reachTop", &ShownFlag::reachTop);
        flag.RegisterMember("picked", &ShownFlag::picked);
    }
    model.RegisterArray<std::vector<ShownFlag>>();
    if (auto vehicle = model.RegisterStruct<ShownVehicle>())
    {
        vehicle.RegisterMember("name", &ShownVehicle::name);
        vehicle.RegisterMember("icon", &ShownVehicle::icon);
        vehicle.RegisterMember("count", &ShownVehicle::count);
        vehicle.RegisterMember("delay", &ShownVehicle::delay);
        vehicle.RegisterMember("line", &ShownVehicle::line);
        vehicle.RegisterMember("later", &ShownVehicle::later);
    }
    model.RegisterArray<std::vector<ShownVehicle>>();
    if (auto fact = model.RegisterStruct<ShownFact>())
    {
        fact.RegisterMember("label", &ShownFact::label);
        fact.RegisterMember("value", &ShownFact::value);
    }
    model.RegisterArray<std::vector<ShownFact>>();
    if (auto line = model.RegisterStruct<ShownLine>())
    {
        line.RegisterMember("place", &ShownLine::place);
        line.RegisterMember("middle", &ShownLine::middle);
        line.RegisterMember("name", &ShownLine::name);
        line.RegisterMember("metres", &ShownLine::metres);
    }
    model.RegisterArray<std::vector<ShownLine>>();

    if (auto choice = model.RegisterStruct<ShownChoice>())
    {
        choice.RegisterMember("name", &ShownChoice::name);
        choice.RegisterMember("label", &ShownChoice::label);
        choice.RegisterMember("on", &ShownChoice::on);
    }
    model.RegisterArray<std::vector<ShownChoice>>();

    model.Bind("cardOn", &m_on);
    model.Bind("cardChoices", &m_choices);
    model.Bind("cardChoosing", &m_choosing);
    model.Bind("cardTimes", &m_times);
    model.Bind("cardPointing", &m_pointing);
    model.Bind("cardLine", &m_line);
    model.Bind("cardTold", &m_told);
    model.Bind("cardToldMore", &m_toldMore);
    model.Bind("cardToldTake", &m_toldTake);
    model.Bind("cardReaching", &m_reaching);
    model.Bind("cardPicked", &m_picked);
    model.Bind("cardPickedLeft", &m_pickedLeft);
    model.Bind("pickedName", &m_pickedName);
    model.Bind("pickedState", &m_pickedState);
    model.Bind("pickedIcon", &m_pickedIcon);
    model.Bind("pickedFacts", &m_pickedFacts);
    model.Bind("pickedSide1", &m_pickedSide[0]);
    model.Bind("pickedSide2", &m_pickedSide[1]);
    model.Bind("pickedVehicles1", &m_pickedVehicles[0]);
    model.Bind("pickedVehicles2", &m_pickedVehicles[1]);
    model.Bind("cardHeld1", &m_held[0]);
    model.Bind("cardHeld2", &m_held[1]);
    model.Bind("cardHeldIcon1", &m_heldIcon[0]);
    model.Bind("cardHeldIcon2", &m_heldIcon[1]);
    model.Bind("cardFree", &m_free);
    model.Bind("cardFreeIcon", &m_freeIcon);
    model.Bind("cardPoled", &m_poled);
    model.Bind("cardOpen", &m_open);
    model.Bind("cardHatched", &m_hatched);
    model.Bind("cardGridded", &m_gridded);
    model.Bind("cardNamed", &m_named);
    model.Bind("cardInset", &m_inset);
    model.Bind("cardInsetLeft", &m_insetLeft);
    model.Bind("cardToldRight", &m_toldRight);
    model.Bind("cardToldHigh", &m_toldHigh);
    model.Bind("cardZoomed", &m_zoomed);
    model.Bind("cardTitle", &m_title);
    model.Bind("cardKind", &m_kind);
    model.Bind("cardGround", &m_ground);
    model.Bind("cardHatching", &m_hatching);
    model.Bind("cardOrigin", &m_origin);
    model.Bind("groundSize", &m_groundSize);
    model.Bind("groundLeft", &m_groundLeft);
    model.Bind("groundTop", &m_groundTop);
    model.Bind("sheetSize", &m_sheetSize);
    model.Bind("sheetLeft", &m_sheetLeft);
    model.Bind("sheetTop", &m_sheetTop);
    model.Bind("seenSize", &m_seenSize);
    model.Bind("seenLeft", &m_seenLeft);
    model.Bind("seenTop", &m_seenTop);
    model.Bind("cardTeam1", &m_team[0]);
    model.Bind("cardTeam2", &m_team[1]);
    model.Bind("cardBanner1", &m_banner[0]);
    model.Bind("cardBanner2", &m_banner[1]);
    model.Bind("cardTickets1", &m_tickets[0]);
    model.Bind("cardTickets2", &m_tickets[1]);
    model.Bind("cardFlags", &m_flags);
    model.Bind("cardSpots", &m_spots);
    model.Bind("cardColumns", &m_columns);
    model.Bind("cardRows", &m_rows);
    model.Bind("cardBand1", &m_band[0]);
    model.Bind("cardBand2", &m_band[1]);
    model.Bind("cardList0", &m_list[0]);
    model.Bind("cardList1", &m_list[1]);
    model.Bind("cardList2", &m_list[2]);
    model.Bind("cardGain1", &m_gain[0]);
    model.Bind("cardGain2", &m_gain[1]);

    model.BindEventCallback("cardList", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        openList(!m_open);
    });
    model.BindEventCallback("cardShow", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const bool open = !told.empty() && told[0].Get<bool>();
        if (open != m_open)
            m_game.sound("buttonPress");
        openList(open);
    });
    model.BindEventCallback("cardZoom", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) { zoom(event); });
    model.BindEventCallback("cardPoint", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        point(told.empty() ? -1 : told[0].Get<int>(), told.size() > 1);
    });
    // A click on the ground lets go of the flag, but not the end of a pull.
    model.BindEventCallback("cardPick", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int flag = told.empty() ? -1 : told[0].Get<int>();
        if (flag < 0 && (m_dragged || m_pick < 0))
            return;
        event.StopPropagation();                // or the ground below would take it back
        m_game.sound("buttonPress");
        pick(flag == m_pick ? -1 : flag);
    });
    model.BindEventCallback("cardStep", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.sound("buttonPress");
        const double times = told.empty() ? 0.0 : told[0].Get<float>();
        closer(0.5, 0.5, times > 0.0 ? times : 1.0 / m_toZoom);     // 0: all of it again
    });
    model.BindEventCallback("cardNear", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        double x, y;
        if (pointed(event, x, y))
            closer(x, y, 2.0);
    });
    model.BindEventCallback("cardLook", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        put(m_choosing, !m_choosing, "cardChoosing");
    });
    model.BindEventCallback("cardToggle", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (told.empty())
            return;
        m_game.sound("buttonPress");
        const std::string part = told[0].Get<Rml::String>();
        m_game.showOnCard(part, !m_game.cardShows(part));           // show() sees it before the next frame
    });
    model.BindEventCallback("cardDrag", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) { drag(event); });
    model.BindEventCallback("cardHold", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        m_fromX = event.GetParameter<float>("mouse_x", 0.0f);
        m_fromY = event.GetParameter<float>("mouse_y", 0.0f);
        m_dragged = false;
    });
}

std::string Card::teamName(const std::string& team) const
{
    const std::string text = m_text("team." + team);
    return text == "team." + team ? team : text;
}

// calcStartTickets of the game modes: int(tickets * ratio / 100.0)
std::string Card::ticketsOf(const MapCard& card, int side, int percent)
{
    return card.tickets[side] < 0 ? std::string() : std::to_string(static_cast<int>(card.tickets[side] * (percent / 100.0)));
}

bool Card::turns()
{
    const bool now = m_turns;
    m_turns = false;
    return now;
}

void Card::show(const std::shared_ptr<const MapCard>& card, int percent)
{
    // A ground takes 22 MB: that of a level which is no longer shown is not kept.
    for (const std::string& old : m_gone)
        if (!old.empty() && std::find(m_images.begin(), m_images.end(), old) == m_images.end())
            Rml::ReleaseTexture(old);
    m_gone.clear();
    std::string options;
    for (const char* one : { "hatching", "grid", "names", "inset", "vehicles", "delays", "poles", "reach", "later" })
        options += m_game.cardShows(one) ? '1' : '0';
    if (card == m_card && percent == m_percent && options == m_options)
        return;
    const bool other = card != m_card;
    m_turns = m_turns || other || options != m_options;
    m_card = card;
    m_percent = percent;
    m_options = options;
    put(m_on, card && !card->ground.empty(), "cardOn");
    if (other)
    {
        put(m_open, false, "cardOpen");
        put(m_choosing, false, "cardChoosing");
        m_zoom = m_toZoom = 1.0;
        m_x = m_y = m_toX = m_toY = 0.0;
        m_line = -2;
        m_pick = -1;
    }
    m_gone.swap(m_images);
    if (card)
    {
        m_images.push_back(card->ground);
        m_images.push_back(card->hatching);
        fill(*card);
        place();
        const int line = m_line, flag = m_pick;
        m_line = -2;
        point(other || line >= static_cast<int>(card->vehicles.size()) ? -1 : line, false);
        pick(flag);
    }
}

void Card::fill(const MapCard& card)
{
    const bool hatching = m_options[0] == '1', grid = m_options[1] == '1', names = m_options[2] == '1', inset = m_options[3] == '1',
               spots = m_options[4] == '1', delays = m_options[5] == '1', later = m_options[8] == '1';
    put(m_poled, m_options[6] == '1', "cardPoled");
    put(m_reaching, m_options[7] == '1', "cardReaching");
    m_choices.clear();
    const std::pair<const char*, bool> choices[] = { { "poles", m_poled }, { "names", names }, { "reach", m_reaching }, { "vehicles", spots }, { "later", later },
                                                     { "hatching", hatching }, { "grid", grid }, { "inset", inset } };
    for (const auto& one : choices)
    {
        ShownChoice choice;
        choice.name = one.first;
        choice.label = m_text(std::string("card.") + one.first);
        choice.on = one.second;
        m_choices.push_back(choice);
    }
    m_model.DirtyVariable("cardChoices");
    put(m_title, Rml::String(card.title), "cardTitle");
    put(m_kind, Rml::String(m_text(card.mode) + (card.size ? "  \xC2\xB7  " + std::to_string(card.size) + " " + m_text("load.players") : std::string())), "cardKind");
    put(m_ground, image(card.ground, card.zoom > 0.0 ? "fill" : "cover"), "cardGround");
    put(m_hatching, image(card.hatching, "fill"), "cardHatching");
    put(m_hatched, hatching && !card.hatching.empty(), "cardHatched");
    put(m_named, names, "cardNamed");
    put(m_inset, inset && card.zoom > 1.2, "cardInset");
    put(m_groundSize, part(card.zoom > 0.0 ? card.zoom : 1.0), "groundSize");
    put(m_groundLeft, part(card.left), "groundLeft");
    put(m_groundTop, part(card.top), "groundTop");

    int held[3] = { 0, 0, 0 };
    std::string icons[3];                       // of a flag that can be taken, or else of a base
    m_flags.clear();
    for (const CardFlag& flag : card.flags)
    {
        ShownFlag shown;
        shown.name = flag.name;
        shown.icon = image(flag.icon, "contain");
        shown.left = part(flag.x);
        shown.top = part(flag.y);
        shown.team = flag.team;
        shown.reachLeft = part(flag.reach[0]);
        shown.reachTop = part(flag.reach[1]);
        shown.reachAcross = part(flag.reach[2]);
        shown.reachAlong = part(flag.reach[3]);
        shown.box = flag.told.box[0] > 0.0 && flag.told.box[1] > 0.0;
        if (shown.box)
            shown.turn = "rotate( " + std::to_string(static_cast<int>(flag.told.turn)) + "deg )";
        m_flags.push_back(shown);
        ++held[flag.team];
        if (icons[flag.team].empty() || !flag.base)
            icons[flag.team] = flag.icon;
    }
    m_model.DirtyVariable("cardFlags");
    put(m_free, held[0] ? Rml::String(std::to_string(held[0]) + " " + m_text(held[0] == 1 ? "card.free" : "card.frees")) : Rml::String(), "cardFree");
    put(m_freeIcon, image(icons[0], "contain"), "cardFreeIcon");
    int below[2] = { 0, 0 };                    // flags in the lower corners: the small map goes where there are fewer
    for (const CardFlag& flag : card.flags)
        if (flag.y > 0.7 && (flag.x < 0.3 || flag.x > 0.7))
            ++below[flag.x > 0.7];
    put(m_insetLeft, below[0] < below[1], "cardInsetLeft");
    m_spots.clear();
    for (const CardSpot& spot : card.spots)
    {
        ShownFlag shown;
        shown.icon = image(spot.icon, "contain");
        shown.left = part(spot.x);
        shown.top = part(spot.y);
        shown.team = spot.team;
        shown.vehicle = spot.vehicle;
        shown.later = spot.later;
        shown.heavy = spots && spot.heavy && !spot.quiet && (later || !spot.later);
        m_spots.push_back(shown);
    }
    m_model.DirtyVariable("cardSpots");

    // Squares of a round number of metres, five to ten in a row.
    m_columns.clear();
    m_rows.clear();
    double square = 50.0;
    for (const double one : { 50.0, 100.0, 200.0, 250.0, 500.0, 1000.0 })
        if (card.metres / one >= 4.5)
            square = one;
    put(m_gridded, grid && card.metres > 0.0, "cardGridded");
    for (int i = 0; card.metres > 0.0 && i * square < card.metres; ++i)
    {
        ShownLine line;
        line.place = part(i * square / card.metres);
        line.middle = part((i + 0.5) * square / card.metres);
        line.metres = i ? std::to_string(static_cast<int>(i * square)) : std::string();
        const bool whole = (i + 0.6) * square < card.metres;       // no name for a square that is cut off
        line.name = whole ? Rml::String(1, static_cast<char>('A' + i % 26)) : Rml::String();
        m_columns.push_back(line);
        line.name = whole ? std::to_string(i + 1) : std::string();
        m_rows.push_back(line);
    }
    m_model.DirtyVariable("cardColumns");
    m_model.DirtyVariable("cardRows");

    for (int t = 0; t < 2; ++t)
    {
        const std::string number = t ? "2" : "1";
        put(m_team[t], Rml::String(teamName(card.team[t])), ("cardTeam" + number).c_str());
        put(m_banner[t], image(card.banner[t], "cover"), ("cardBanner" + number).c_str());
        put(m_tickets[t], Rml::String(ticketsOf(card, t, m_percent)), ("cardTickets" + number).c_str());
        put(m_held[t], card.flags.empty() ? Rml::String() : Rml::String(std::to_string(held[t + 1])), ("cardHeld" + number).c_str());
        put(m_heldIcon[t], image(icons[t + 1], "contain"), ("cardHeldIcon" + number).c_str());
        m_band[t].clear();
        m_gain[t].clear();
    }
    for (std::vector<ShownVehicle>& list : m_list)
        list.clear();
    std::vector<int> counts[2];
    int line = 0;
    for (const CardVehicle& vehicle : card.vehicles)
    {
        ShownVehicle shown;
        shown.line = line++;
        shown.name = nameOf(vehicle);
        shown.icon = image(vehicle.icon, "contain");
        shown.count = std::to_string(vehicle.count);
        shown.delay = delays ? delayOf(vehicle.soonest, vehicle.latest, m_text("card.to")) : std::string();
        shown.later = vehicle.later;
        (vehicle.later && vehicle.team ? m_gain[vehicle.team - 1] : m_list[vehicle.team]).push_back(shown);
        if (vehicle.team == 0)
            continue;
        std::vector<ShownVehicle>& band = m_band[vehicle.team - 1];
        std::vector<int>& count = counts[vehicle.team - 1];
        size_t at = 0;
        while (at < band.size() && (band[at].name != shown.name || band[at].icon != shown.icon))
            ++at;
        if (at < band.size() && vehicle.later && !band[at].later)
            continue;                           // it has some of these from the start: that is their number
        if (at == band.size())
        {
            band.push_back(shown);
            count.push_back(0);
        }
        count[at] += vehicle.count;
        band[at].count = std::to_string(count[at]);
    }
    // One row: what does not fit is in the list, which the last place tells.
    const std::size_t most = 7;
    for (int t = 0; t < 2; ++t)
        if (m_band[t].size() > most)
        {
            ShownVehicle more;
            more.count = "+" + std::to_string(m_band[t].size() - (most - 1));
            more.icon = "none";
            m_band[t].resize(most - 1);
            m_band[t].push_back(more);
        }
    for (const char* name : { "cardBand1", "cardBand2", "cardList0", "cardList1", "cardList2", "cardGain1", "cardGain2" })
        m_model.DirtyVariable(name);
}

// Either way the whole of the map comes first.
void Card::openList(bool open)
{
    if (open == m_open)
        return;
    put(m_open, open, "cardOpen");
    put(m_choosing, false, "cardChoosing");
    pick(-1);
    if (!open)
        point(-1, false);
    closer(0.5, 0.5, 1.0 / m_toZoom);
}

std::string Card::nameOf(const CardVehicle& vehicle)
{
    std::string name = vehicle.name.empty() ? m_text("kind." + vehicle.kind) : vehicle.name;
    if (!name.empty() && name[0] >= 'a' && name[0] <= 'z')
        name[0] = static_cast<char>(name[0] - 'a' + 'A');
    return name;
}

void Card::light(const std::vector<bool>& vehicles)
{
    const bool any = std::find(vehicles.begin(), vehicles.end(), true) != vehicles.end();
    for (std::size_t i = 0; i < m_spots.size() && i < m_card->spots.size(); ++i)
    {
        const CardSpot& spot = m_card->spots[i];
        m_spots[i].lit = any ? spot.vehicle >= 0 && spot.vehicle < static_cast<int>(vehicles.size()) && vehicles[spot.vehicle] : m_pick >= 0 && spot.flag == m_pick;
    }
    for (std::size_t i = 0; i < m_flags.size(); ++i)
    {
        m_flags[i].lit = !any && static_cast<int>(i) == m_pick;
        m_flags[i].picked = static_cast<int>(i) == m_pick;
        for (std::size_t v = 0; any && v < vehicles.size(); ++v)
        {
            const std::vector<int>& flags = m_card->vehicles[v].flags;
            if (vehicles[v] && std::find(flags.begin(), flags.end(), static_cast<int>(i)) != flags.end())
                m_flags[i].lit = true;
        }
    }
    m_model.DirtyVariable("cardSpots");
    m_model.DirtyVariable("cardFlags");
    put(m_pointing, any || m_pick >= 0, "cardPointing");
}

void Card::goTo(const std::vector<bool>& vehicles)
{
    double low[2] = { 1.0, 1.0 }, high[2] = { 0.0, 0.0 };
    for (const CardSpot& spot : m_card->spots)
    {
        if (spot.vehicle < 0 || spot.vehicle >= static_cast<int>(vehicles.size()) || !vehicles[spot.vehicle])
            continue;
        low[0] = std::min(low[0], spot.x);
        low[1] = std::min(low[1], spot.y);
        high[0] = std::max(high[0], spot.x);
        high[1] = std::max(high[1], spot.y);
    }
    if (low[0] > high[0])
        return;                                 // none of them has a place
    const double least = std::max(0.2, m_card->metres > 0.0 ? 250.0 / m_card->metres : 0.0);        // so that one sees where that is
    const double side = std::min(1.0, std::max(least, 1.5 * std::max(high[0] - low[0], high[1] - low[1])));
    m_toZoom = std::min(kMostZoom, 1.0 / side);
    m_toX = (low[0] + high[0]) / 2.0 - 0.5 / m_toZoom;
    m_toY = (low[1] + high[1]) / 2.0 - 0.5 / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
}

void Card::goToFlag(const CardFlag& flag)
{
    double side = std::max(0.24, 2.5 * std::max(flag.reach[2], flag.reach[3]));
    for (const CardSpot& spot : m_card->spots)
        if (spot.flag == m_pick && std::fabs(spot.x - flag.x) < 0.2 && std::fabs(spot.y - flag.y) < 0.2)       // not the boats of the other shore
            side = std::max(side, 4.6 * std::max(std::fabs(spot.x - flag.x), std::fabs(spot.y - flag.y)));
    side = std::min(1.0, side);
    m_toZoom = std::min(kMostZoom, 1.0 / side);
    m_toX = flag.x - (m_pickedLeft ? 0.76 : 0.24) / m_toZoom;
    m_toY = flag.y - 0.5 / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
}

void Card::point(int line, bool alike)
{
    if (!m_card || line >= static_cast<int>(m_card->vehicles.size()) || (line == m_line && line < 0))
        return;
    if (line < 0 && m_open)
        return;                                 // the last one stays while the pointer goes to the map, where the wheel is
    int count = 0;
    std::string delays, flags;
    const auto told = [&](const CardVehicle& one) {
        return line >= 0 && one.team == m_card->vehicles[line].team && one.name == m_card->vehicles[line].name && one.icon == m_card->vehicles[line].icon
            && one.later == m_card->vehicles[line].later;
    };
    std::vector<bool> lit(m_card->vehicles.size());
    for (std::size_t i = 0; i < lit.size(); ++i)
    {
        const CardVehicle& one = m_card->vehicles[i];
        lit[i] = static_cast<int>(i) == line || (alike && told(one));
        if (!lit[i])
            continue;
        count += one.count;
        const std::string delay = delayOf(one.soonest, one.latest, m_text("card.to"));
        if (!delay.empty() && m_options.size() > 5 && m_options[5] == '1')
            delays += (delays.empty() ? "" : ", ") + delay;
        for (const int flag : one.flags)
            if (one.later && flag >= 0 && flag < static_cast<int>(m_card->flags.size()))
                flags += (flags.empty() ? "" : ", ") + m_card->flags[flag].name;
    }
    light(lit);
    if (line >= 0)                              // the words stay while they fade
    {
        if (m_open)
            goTo(lit);
        // In the corner where they hide none of these vehicles. The buttons and the small map have one each.
        int hidden[3] = { 0, 0, 0 };            // low on the left, low on the right, high on the left
        for (const CardSpot& spot : m_card->spots)
        {
            if (spot.vehicle < 0 || spot.vehicle >= static_cast<int>(lit.size()) || !lit[spot.vehicle])
                continue;
            const double x = (spot.x - m_x) * m_zoom, y = (spot.y - m_y) * m_zoom;
            hidden[0] += x < 0.5 && y > 0.85;
            hidden[1] += x > 0.5 && y > 0.85;
            hidden[2] += x < 0.5 && y < 0.15;
        }
        if (m_inset || m_zoomed)
            hidden[m_insetLeft ? 0 : 1] += 1000;
        const int corner = static_cast<int>(std::min_element(hidden, hidden + 3) - hidden);
        put(m_toldRight, corner == 1, "cardToldRight");
        put(m_toldHigh, corner == 2, "cardToldHigh");
        const CardVehicle& one = m_card->vehicles[line];
        put(m_told, Rml::String(nameOf(one) + "  \xC3\x97 " + std::to_string(count)), "cardTold");
        put(m_toldMore, Rml::String(delays.empty() ? std::string() : m_text("card.back") + " " + delays), "cardToldMore");
        put(m_toldTake, Rml::String(flags.empty() ? std::string() : m_text("card.take") + " " + flags), "cardToldTake");
    }
    put(m_line, line, "cardLine");
}

// What the rules of the mod make of these numbers: gpm_cq.py lets one soldier more than the enemy lower a flag in timeToLoseControl
// and raise his own in timeToGetControl.
void Card::pick(int flag)
{
    const int before = m_pick;
    m_pick = m_card && flag >= 0 && flag < static_cast<int>(m_card->flags.size()) ? flag : -1;
    if (m_pick >= 0 && before < 0)
    {
        m_beforeZoom = m_toZoom;
        m_beforeX = m_toX;
        m_beforeY = m_toY;
    }
    else if (m_pick < 0 && before >= 0)
    {
        m_toZoom = m_beforeZoom;
        m_toX = m_beforeX;
        m_toY = m_beforeY;
    }
    if (m_card)
    {
        std::vector<bool> lit(m_card->vehicles.size());
        if (m_pick < 0 && m_line >= 0 && m_line < static_cast<int>(lit.size()))
            lit[m_line] = true;
        light(lit);
    }
    put(m_picked, m_pick >= 0, "cardPicked");
    if (m_pick < 0)
        return;                                 // the words stay while they fade
    const CardFlag& one = m_card->flags[m_pick];
    const auto with = [this](const char* name, const std::string& what) {
        std::string text = m_text(name);
        if (text.find('#') != std::string::npos)
            text.replace(text.find('#'), 1, what);
        return Rml::String(text);
    };
    if (m_pick != before)
    {
        put(m_pickedLeft, one.x > 0.5, "cardPickedLeft");       // the words are on the side where the flag is not
        goToFlag(one);
    }
    put(m_pickedName, Rml::String(one.name), "pickedName");
    put(m_pickedIcon, image(one.icon, "contain"), "pickedIcon");
    const std::string owner = one.team ? teamName(m_card->team[one.team - 1]) : std::string();
    put(m_pickedState, one.team ? with(one.base ? "card.baseOf" : "card.heldBy", owner) : Rml::String(m_text("card.nobody")), "pickedState");

    m_pickedFacts.clear();
    const auto fact = [this](const char* name, const std::string& value) {
        ShownFact shown;
        shown.label = m_text(name);
        shown.value = value;
        m_pickedFacts.push_back(shown);
    };
    const auto whole = [](double value) { return std::to_string(static_cast<int>(value + 0.5)); };
    const dice::hfe::mapinfo::Flag& told = one.told;
    if (!one.base)
    {
        const bool box = told.box[0] > 0.0 && told.box[1] > 0.0;
        fact("card.radius", box ? whole(told.box[0]) + " \xC3\x97 " + whole(told.box[1]) + " m" : whole(told.radius) + " m");
        if (told.radiusVehicle >= 0.0)
            fact("card.radiusVehicle", told.radiusVehicle > 0.0 ? whole(told.radiusVehicle) + " m" : m_text("load.no"));
        fact("card.takes", whole((one.team ? told.toLose : 0.0) + told.toGet) + " s");
        if (told.least > 1)
            fact("card.least", std::to_string(told.least));
        if (told.only == 1 || told.only == 2)
            fact("card.onlyFor", teamName(m_card->team[told.only - 1]));
        if (told.loss > 0)
            fact("card.loss", std::to_string(told.loss));
    }
    if (told.value[0] > 0 || told.value[1] > 0)
        fact("card.worth", std::to_string(told.value[0]) + " / " + std::to_string(told.value[1]));
    m_model.DirtyVariable("pickedFacts");

    for (int t = 0; t < 2; ++t)
    {
        std::vector<int> counts(m_card->vehicles.size());
        for (const CardSpot& spot : m_card->spots)
            if (spot.flag == m_pick && spot.vehicle >= 0 && spot.vehicle < static_cast<int>(counts.size()) && m_card->vehicles[spot.vehicle].team == t + 1)
                ++counts[spot.vehicle];
        m_pickedVehicles[t].clear();
        bool later = false;
        for (std::size_t i = 0; i < counts.size(); ++i)
        {
            if (!counts[i])
                continue;
            const CardVehicle& vehicle = m_card->vehicles[i];
            ShownVehicle shown;
            shown.name = nameOf(vehicle);
            shown.icon = image(vehicle.icon, "contain");
            shown.count = std::to_string(counts[i]);
            shown.delay = m_options.size() > 5 && m_options[5] == '1' ? delayOf(vehicle.soonest, vehicle.latest, m_text("card.to")) : std::string();
            shown.line = static_cast<int>(i);
            shown.later = vehicle.later;
            later = later || vehicle.later;
            m_pickedVehicles[t].push_back(shown);
        }
        const std::string number = t ? "2" : "1";
        m_model.DirtyVariable("pickedVehicles" + number);
        put(m_pickedSide[t], later ? with("card.gainOf", teamName(m_card->team[t])) : Rml::String(teamName(m_card->team[t])), ("pickedSide" + number).c_str());
    }
}

void Card::within(double zoom, double& x, double& y)
{
    x = std::max(0.0, std::min(1.0 - 1.0 / zoom, x));
    y = std::max(0.0, std::min(1.0 - 1.0 / zoom, y));
}

// By equal parts of the ground that is seen, so that the point which was zoomed to stays below the pointer on the way.
void Card::move(double seconds)
{
    if (m_zoom == m_toZoom && m_x == m_toX && m_y == m_toY)
        return;
    const double left = std::exp(-14.0 * seconds), seen = 1.0 / m_toZoom + (1.0 / m_zoom - 1.0 / m_toZoom) * left;
    m_x = m_toX + (m_x - m_toX) * left;
    m_y = m_toY + (m_y - m_toY) * left;
    m_zoom = 1.0 / seen;
    if (std::fabs(seen - 1.0 / m_toZoom) + std::fabs(m_x - m_toX) + std::fabs(m_y - m_toY) < 0.0004)
    {
        m_zoom = m_toZoom;
        m_x = m_toX;
        m_y = m_toY;
    }
    place();
}

void Card::place()
{
    within(m_zoom, m_x, m_y);
    put(m_zoomed, m_zoom > 1.001, "cardZoomed");
    char times[16];
    std::snprintf(times, sizeof(times), m_zoom < 1.05 || std::fabs(m_zoom - std::floor(m_zoom + 0.5)) < 0.05 ? "%.0f" : "%.1f", m_zoom);
    put(m_times, Rml::String(times), "cardTimes");
    put(m_origin, Rml::String(m_x > 0.0 || m_y > 0.0 ? "m" : "0 m"), "cardOrigin");
    put(m_sheetSize, part(m_zoom), "sheetSize");
    put(m_sheetLeft, part(-m_x * m_zoom), "sheetLeft");
    put(m_sheetTop, part(-m_y * m_zoom), "sheetTop");
    if (!m_card || m_card->zoom <= 0.0)
        return;
    put(m_seenSize, part(1.0 / m_zoom / m_card->zoom), "seenSize");
    put(m_seenLeft, part((m_x - m_card->left) / m_card->zoom), "seenLeft");
    put(m_seenTop, part((m_y - m_card->top) / m_card->zoom), "seenTop");
}

void Card::zoom(Rml::Event& event)
{
    double x, y;
    const float turned = event.GetParameter<float>("wheel_delta_y", 0.0f);
    if (turned == 0.0f || !pointed(event, x, y))
        return;
    closer(x, y, std::pow(1.25, -turned));
    event.StopPropagation();
}

// What is at that point stays there.
void Card::closer(double x, double y, double times)
{
    const double under[] = { m_toX + x / m_toZoom, m_toY + y / m_toZoom };
    m_toZoom = std::max(1.0, std::min(kMostZoom, m_toZoom * times));
    m_toX = under[0] - x / m_toZoom;
    m_toY = under[1] - y / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
}

void Card::drag(Rml::Event& event)
{
    Rml::Element* const frame = event.GetCurrentElement();
    const Rml::Vector2f size = frame ? frame->GetBox().GetSize() : Rml::Vector2f();
    if (size.x <= 0.0f || size.y <= 0.0f)
        return;
    m_dragged = true;
    const double x = event.GetParameter<float>("mouse_x", 0.0f), y = event.GetParameter<float>("mouse_y", 0.0f);
    m_toX -= (x - m_fromX) / size.x / m_toZoom;
    m_toY -= (y - m_fromY) / size.y / m_toZoom;
    m_fromX = x;
    m_fromY = y;
    within(m_toZoom, m_toX, m_toY);
    m_x = m_toX;                                // it stays below the hand
    m_y = m_toY;
    m_zoom = m_toZoom;
    place();
}

} // namespace modernmenu
#endif // BF2_MODERN_MENU_UI
