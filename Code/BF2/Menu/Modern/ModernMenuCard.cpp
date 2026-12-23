// [CHOSEN, not recovered] See ModernMenuCard.h and docs/modern-menu.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuCard.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {
namespace {

const char* const kLayers[] = { "hatching", "grid", "names", "inset", "vehicles", "light", "later", "assets", "guns", "delays", "poles", "reach" };     // Card::Layer
const char* const kStrips[] = { "cardStrip0", "cardStrip1", "cardStrip2" };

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

// Mods write 9999 seconds for what does not come back.
bool comesOnce(double soonest) { return soonest >= 3600.0; }

// "50 s", "6 min", "50-70 s", "120-260 s", "2-5 min", with the long line between two numbers
std::string delayOf(double soonest, double latest, const std::string& once)
{
    if (soonest < 0.0 && latest < 0.0)
        return std::string();
    if (comesOnce(soonest))
        return once;
    const int from = static_cast<int>(std::max(0.0, soonest) + 0.5), until = static_cast<int>(std::max(soonest, latest) + 0.5);
    const bool minutes = until >= 120 && from % 60 == 0 && until % 60 == 0;
    const int each = minutes ? 60 : 1;
    const std::string last = std::to_string(until / each) + (minutes ? " min" : " s");
    return from == until ? last : std::to_string(from / each) + "\xE2\x80\x93" + last;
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
        flag.RegisterMember("shift", &ShownFlag::shift);
        flag.RegisterMember("above", &ShownFlag::above);
        flag.RegisterMember("away", &ShownFlag::away);
        flag.RegisterMember("crowded", &ShownFlag::crowded);
        flag.RegisterMember("held", &ShownFlag::held);
        flag.RegisterMember("sort", &ShownFlag::sort);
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
        vehicle.RegisterMember("head", &ShownVehicle::head);
        vehicle.RegisterMember("team", &ShownVehicle::team);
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

    if (auto photo = model.RegisterStruct<ShownPhoto>())
    {
        photo.RegisterMember("image", &ShownPhoto::image);
        photo.RegisterMember("number", &ShownPhoto::number);
        photo.RegisterMember("chosen", &ShownPhoto::chosen);
    }
    model.RegisterArray<std::vector<ShownPhoto>>();

    if (auto place = model.RegisterStruct<ShownPlace>())
    {
        place.RegisterMember("left", &ShownPlace::left);
        place.RegisterMember("top", &ShownPlace::top);
        place.RegisterMember("chosen", &ShownPlace::chosen);
        place.RegisterMember("open", &ShownPlace::open);
        place.RegisterMember("leader", &ShownPlace::leader);
    }
    model.RegisterArray<std::vector<ShownPlace>>();

    model.Bind("cardPlaces", &m_places);
    model.Bind("cardTab", &m_tab);
    model.Bind("cardPhotographed", &m_photographed);
    model.Bind("cardPhotos", &m_photos);
    model.Bind("cardLooking", &m_looking);
    model.Bind("cardPhotoTold", &m_photoTold);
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
    model.Bind("cardHeld1", &m_flagsOf[0]);
    model.Bind("cardHeld2", &m_flagsOf[1]);
    model.Bind("cardHeldIcon1", &m_flagIcon[0]);
    model.Bind("cardHeldIcon2", &m_flagIcon[1]);
    model.Bind("cardFull", &m_full);
    for (int strip = 0; strip < 3; ++strip)
    {
        model.Bind("cardBefore" + std::to_string(strip), &m_strips[strip].before);
        model.Bind("cardAfter" + std::to_string(strip), &m_strips[strip].after);
    }
    model.Bind("cardFree", &m_free);
    model.Bind("cardFreeIcon", &m_freeIcon);
    model.Bind("cardPoled", &m_poled);
    model.Bind("cardOpen", &m_open);
    model.Bind("cardHatched", &m_hatched);
    if (auto tile = model.RegisterStruct<ShownTile>())
    {
        tile.RegisterMember("left", &ShownTile::left);
        tile.RegisterMember("top", &ShownTile::top);
        tile.RegisterMember("picture", &ShownTile::picture);
    }
    model.RegisterArray<std::vector<ShownTile>>();
    model.Bind("cardTiles", &m_tiles);
    model.Bind("tileSize", &m_tileSize);
    model.Bind("cardGridded", &m_gridded);
    model.Bind("cardNamed", &m_named);
    model.Bind("cardDelaying", &m_delaying);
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
    model.Bind("sheetWidth", &m_sheetWidth);
    model.Bind("sheetHeight", &m_sheetHeight);
    model.Bind("sheetLeft", &m_sheetLeft);
    model.Bind("sheetTop", &m_sheetTop);
    model.Bind("seenWidth", &m_seenWidth);
    model.Bind("seenHeight", &m_seenHeight);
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
    model.Bind("cardBand0", &m_band[0]);
    model.Bind("cardBand1", &m_band[1]);
    model.Bind("cardBand2", &m_band[2]);
    model.Bind("cardList0", &m_list[0]);
    model.Bind("cardList1", &m_list[1]);
    model.Bind("cardList2", &m_list[2]);

    model.BindEventCallback("cardList", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        open(m_tab == 1 ? 0 : 1);
    });
    model.BindEventCallback("cardShow", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int tab = told.empty() ? 0 : told[0].Get<int>();
        if (tab != m_tab)
            m_game.sound("buttonPress");
        open(tab);
    });
    model.BindEventCallback("cardPlace", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int place = told.empty() ? -1 : told[0].Get<int>();
        event.StopPropagation();
        if (place >= 0 && place < static_cast<int>(m_groups.size()) && m_places[place].open && m_choosePlace)
            m_choosePlace(m_groups[place]);
    });
    model.BindEventCallback("cardPhoto", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();                // the ground of the large one closes it
        m_game.sound("buttonPress");
        look(told.empty() ? -1 : told[0].Get<int>());
    });
    model.BindEventCallback("cardPhotoStep", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();
        step(told.empty() ? 1 : told[0].Get<int>());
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
        if (times > 0.0)
            closer(0.5, 0.5, times);
        else
            whole();                            // 0: all of it again
    });
    model.BindEventCallback("cardFullScreen", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        event.StopPropagation();
        m_game.sound("buttonPress");
        fullScreen(!m_full);
    });
    model.BindEventCallback("cardSlide", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();
        const int strip = told.empty() ? 0 : told[0].Get<int>(), way = told.size() > 1 ? told[1].Get<int>() : 0;
        const float turned = event.GetParameter<float>("wheel_delta_y", 0.0f);
        if (way || turned != 0.0f)
            slideBy(strip, way ? way : turned > 0.0f ? 1 : -1, way != 0);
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
        m_held = true;
        m_glideX = m_glideY = 0.0;              // a hand on it stops it
        m_pulled = 0.0;
    });
    model.BindEventCallback("cardLetGo", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_held = false;
        // Only when it was still moving: who stops first and lets go then wants it there.
        if (Rml::GetSystemInterface()->GetElapsedTime() - m_pulled > 0.06)
            m_glideX = m_glideY = 0.0;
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
    for (const char* one : kLayers)
        options += m_game.cardShows(one) ? '1' : '0';
    if (card == m_card && percent == m_percent && options == m_options)
        return;
    // The same level with other owners of the flags, or under other rules, keeps what the player looks at.
    const bool other = !card || !m_card || card->level != m_card->level || card->mode != m_card->mode || card->size != m_card->size;
    m_turns = m_turns || other || options != m_options;
    m_card = card;
    m_percent = percent;
    m_options = options;
    put(m_on, card && !card->ground.empty(), "cardOn");
    if (other)
    {
        // Who looks at the photos of one level after the other keeps that page.
        put(m_photographed, card && !card->photos.empty(), "cardPhotographed");
        put(m_tab, m_tab == 2 && m_photographed ? 2 : 0, "cardTab");
        put(m_open, false, "cardOpen");
        put(m_choosing, false, "cardChoosing");
        if (!card || card->photos != m_photoFiles)
            letPhotosGo();
        whole();
        m_zoom = m_toZoom;
        m_x = m_toX;
        m_y = m_toY;
        m_line = -2;
        m_pick = -1;
        for (Strip& strip : m_strips)
            strip.to = 0.0;
    }
    m_gone.swap(m_images);
    if (card)
    {
        m_images.push_back(card->ground);
        m_images.push_back(card->hatching);
        // On the whole screen more of the ground is seen than the square of the card: the squares beside it are hatched, too.
        m_tiles.clear();
        for (int place = 0; place < 9 && card->zoom > 1.02 && card->hatching.size() > 4; ++place)
        {
            const int east = place % 3 - 1, south = place / 3 - 1;
            const double size = 1.0 / card->zoom, left = (east - card->left) * size, top = (south - card->top) * size;
            if ((!east && !south) || left > 0.98 || top > 0.98 || left + size < 0.02 || top + size < 0.02)
                continue;
            m_images.push_back(card->hatching.substr(0, card->hatching.size() - 4) + "." + std::to_string(east) + "." + std::to_string(south) + ".tga");
            m_tiles.push_back({ part(left), part(top), image(m_images.back(), "fill") });
        }
        put(m_tileSize, part(card->zoom > 0.0 ? 1.0 / card->zoom : 1.0), "tileSize");
        m_model.DirtyVariable("cardTiles");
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
    put(m_poled, shows(Poles), "cardPoled");
    put(m_reaching, shows(Reach), "cardReaching");
    m_choices.clear();
    for (const Layer one : { Poles, Names, Reach, Vehicles, Light, Later, Assets, Guns, Hatching, Grid, Inset })
    {
        ShownChoice choice;
        choice.name = kLayers[one];
        choice.label = m_text(std::string("card.") + kLayers[one]);
        choice.on = shows(one);
        m_choices.push_back(choice);
    }
    m_model.DirtyVariable("cardChoices");
    put(m_title, Rml::String(card.title), "cardTitle");
    put(m_kind, Rml::String(m_text(card.mode) + (card.size ? "  \xC2\xB7  " + std::to_string(card.size) + " " + m_text("load.players") : std::string())), "cardKind");
    put(m_ground, image(card.ground, card.zoom > 0.0 ? "fill" : "cover"), "cardGround");
    put(m_hatching, image(card.hatching, "fill"), "cardHatching");
    put(m_hatched, shows(Hatching) && !card.hatching.empty(), "cardHatched");
    put(m_named, shows(Names), "cardNamed");
    put(m_delaying, shows(Delays), "cardDelaying");         // its column stays where a vehicle has none: the numbers are below each other
    put(m_inset, shows(Inset) && card.zoom > 1.2, "cardInset");
    put(m_groundSize, part(card.zoom > 0.0 ? card.zoom : 1.0), "groundSize");
    put(m_groundLeft, part(card.left), "groundLeft");
    put(m_groundTop, part(card.top), "groundTop");

    int held[3] = { 0, 0, 0 };
    std::string icons[3];                       // of a flag that can be taken, or else of a base
    m_flags.clear();
    m_namesSettled = false;
    for (const CardFlag& flag : card.flags)
    {
        ShownFlag shown;
        shown.name = shortName(flag.name);              // all of it is in the box about the flag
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
    put(m_free, held[0] ? Rml::String(std::to_string(held[0])) : Rml::String(), "cardFree");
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
        shown.held = spot.held;
        shown.sort = spot.sort;
        const bool wanted = spot.sort == Asset ? shows(Assets) : spot.sort == Gun ? shows(Guns) : shows(spot.heavy ? Vehicles : Light);
        shown.heavy = wanted && !spot.quiet && (shows(Later) || !spot.later);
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
    put(m_gridded, shows(Grid) && card.metres > 0.0, "cardGridded");
    for (int i = 0; card.metres > 0.0 && i * square < card.metres; ++i)
    {
        ShownLine line;
        line.place = part(i * square / card.metres);
        line.middle = part((i + 0.5) * square / card.metres);
        line.metres = i && i * square < 0.955 * card.metres ? std::to_string(static_cast<int>(i * square)) : std::string();     // or the edge cuts it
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
        put(m_flagsOf[t], card.flags.empty() ? Rml::String() : Rml::String(std::to_string(held[t + 1])), ("cardHeld" + number).c_str());
        put(m_flagIcon[t], image(icons[t + 1], "contain"), ("cardHeldIcon" + number).c_str());
    }
    fillVehicles(card);
}

// What a side has for good, what it can lose with a flag, what it gets with one, what its commander uses and the weapons that stay.
// The band has no room for these last, and counts by name; the list has a line for each time until the next one.
void Card::fillVehicles(const MapCard& card)
{
    static const char* const kGroups[] = { "card.ofBase", "card.ofFlag", "card.gain", "card.ofCommander", "card.ofPlace" };
    const auto groupOf = [](const CardVehicle& one) { return one.sort == Gun ? 4 : one.later ? 2 : one.sort == Asset ? 3 : one.held ? 1 : 0; };
    const auto add = [&](std::vector<ShownVehicle>& to, const CardVehicle& vehicle, int line, bool alike) {
        ShownVehicle shown;
        shown.line = line;
        shown.name = nameOf(vehicle);
        shown.icon = image(vehicle.icon, "contain");
        shown.count = std::to_string(vehicle.count);
        shown.delay = shows(Delays) ? delayOf(vehicle.soonest, vehicle.latest, m_text("card.once")) : std::string();
        shown.later = vehicle.later;
        shown.team = vehicle.team;
        for (ShownVehicle& one : to)
            if (alike && !one.head && one.name == shown.name && one.icon == shown.icon && one.team == shown.team && one.later == shown.later)
            {
                one.count = std::to_string(std::atoi(one.count.c_str()) + vehicle.count);
                return;
            }
        to.push_back(shown);
    };
    const auto head = [this](std::vector<ShownVehicle>& to, const char* name) {
        ShownVehicle shown;
        shown.head = true;
        shown.name = m_text(name);
        shown.icon = "none";
        to.push_back(shown);
    };
    for (int t = 0; t < 3; ++t)
    {
        m_band[t].clear();
        m_list[t].clear();
    }
    std::vector<bool> free(card.vehicles.size());       // it waits at a flag of nobody
    for (const CardSpot& spot : card.spots)
        if (spot.vehicle >= 0 && spot.vehicle < static_cast<int>(free.size()) && spot.flag >= 0 && spot.flag < static_cast<int>(card.flags.size())
            && card.flags[spot.flag].team == 0)
            free[spot.vehicle] = true;
    for (int group = 0; group < 5; ++group)
        for (int t = 1; t < 3; ++t)
        {
            std::vector<ShownVehicle> band;
            bool first = true;
            for (std::size_t i = 0; i < card.vehicles.size(); ++i)
            {
                const CardVehicle& vehicle = card.vehicles[i];
                if (vehicle.team != t || groupOf(vehicle) != group)
                    continue;
                if (first)
                    head(m_list[t], kGroups[group]);
                first = false;
                add(m_list[t], vehicle, static_cast<int>(i), false);
                if (group != 4)
                    add(band, vehicle, static_cast<int>(i), true);
            }
            if (band.empty())
                continue;
            head(m_band[t], kGroups[group]);
            m_band[t].insert(m_band[t].end(), band.begin(), band.end());
        }
    // At the flags of nobody: what is there, and what each side gets with one.
    for (std::size_t i = 0; i < card.vehicles.size(); ++i)
    {
        const CardVehicle& vehicle = card.vehicles[i];
        if (vehicle.team == 0)
            add(m_list[0], vehicle, static_cast<int>(i), false);
        if ((vehicle.team == 0 || free[i]) && vehicle.sort == Driven)
            add(m_band[0], vehicle, static_cast<int>(i), true);
    }
    for (const char* name : { "cardBand0", "cardBand1", "cardBand2", "cardList0", "cardList1", "cardList2" })
        m_model.DirtyVariable(name);
}

Rml::Element* Card::element(const char* id) const
{
    for (int i = 0; i < m_context.GetNumDocuments(); ++i)
        if (Rml::Element* const found = m_context.GetDocument(i)->GetElementById(id))
            return found;
    return nullptr;
}

void Card::fullScreen(bool on)
{
    if (on == m_full || (on && !m_card))
        return;
    open(0);
    put(m_full, on, "cardFull");
    put(m_choosing, false, "cardChoosing");
    m_turns = true;
    pick(-1);
    point(-1, false);
    whole();
}

void Card::whole()
{
    m_toZoom = 1.0;
    m_toX = 0.5 - m_wide / 2.0;
    m_toY = 0.5 - m_high / 2.0;
    m_glideX = m_glideY = 0.0;
    within(m_toZoom, m_toX, m_toY);
}

namespace {

// Where the vehicles of a strip begin and end, in pixels from its start.
std::vector<std::pair<double, double>> alongStrip(Rml::Element* shown)
{
    std::vector<std::pair<double, double>> found;
    const double start = shown->GetAbsoluteOffset(Rml::BoxArea::Padding).x - shown->GetScrollLeft();
    for (int i = 0; i < shown->GetNumChildren(); ++i)
    {
        Rml::Element* const one = shown->GetChild(i);
        const double from = one->GetAbsoluteOffset(Rml::BoxArea::Border).x - start, wide = one->GetOffsetWidth();
        found.push_back({ from, from + (one->IsVisible() ? wide : 0.0) });
    }
    return found;
}

}

void Card::slideBy(int strip, int way, bool page)
{
    Rml::Element* const shown = strip < 0 || strip > 2 ? nullptr : element(kStrips[strip]);
    if (!shown)
        return;
    Strip& one = m_strips[strip];
    const double wide = shown->GetClientWidth(), at = one.to;
    double to = way > 0 ? at + (page ? wide : 0.0) : page ? at - wide : 0.0;
    for (const std::pair<double, double>& vehicle : alongStrip(shown))
    {
        if (vehicle.second <= vehicle.first)
            continue;
        if (way > 0 && vehicle.first > at + 1.0 && (!page || vehicle.second > at + wide + 1.0))
        {
            to = vehicle.first;
            break;
        }
        if (way < 0 && page && vehicle.first >= at - wide - 1.0)
        {
            to = vehicle.first;
            break;
        }
        if (way < 0 && !page && vehicle.first < at - 1.0)
            to = vehicle.first;
    }
    one.to = std::max(0.0, std::min(static_cast<double>(shown->GetScrollWidth() - shown->GetClientWidth()), to));
}

void Card::slide(double seconds)
{
    static const char* const kBefore[] = { "cardBefore0", "cardBefore1", "cardBefore2" };
    static const char* const kAfter[] = { "cardAfter0", "cardAfter1", "cardAfter2" };
    for (int i = 0; i < 3; ++i)
    {
        Rml::Element* const shown = element(kStrips[i]);
        if (!shown)
            continue;
        Strip& one = m_strips[i];
        const double most = std::max(0.0, static_cast<double>(shown->GetScrollWidth() - shown->GetClientWidth()));
        one.to = std::min(one.to, most);
        one.at = std::fabs(one.to - one.at) < 0.6 ? one.to : one.to + (one.at - one.to) * std::exp(-12.0 * seconds);
        const float place = static_cast<float>(std::floor(one.at + 0.5));
        if (shown->GetScrollLeft() != place)
            shown->SetScrollLeft(place);
        // a vehicle is there whole or not at all: half a name at the edge reads as a fault
        const std::vector<std::pair<double, double>> along = alongStrip(shown);
        for (size_t k = 0; k < along.size(); ++k)
            if (along[k].second > along[k].first)
                shown->GetChild(static_cast<int>(k))->SetClass("cut", along[k].first < place - 1.5 || along[k].second > place + shown->GetClientWidth() + 1.5);
        put(one.before, one.to > 1.0, kBefore[i]);
        put(one.after, one.to < most - 1.0, kAfter[i]);
    }
}

// Whichever way, the whole of the map comes first.
void Card::open(int tab)
{
    if (tab == m_tab)
        return;
    put(m_tab, tab, "cardTab");
    put(m_open, tab == 1, "cardOpen");
    put(m_choosing, false, "cardChoosing");
    if (tab != 2)
        letPhotosGo();
    if (!m_card)
        return;
    pick(-1);
    if (tab != 1)
        point(-1, false);
    whole();
}

void Card::places(const std::vector<SpawnPlace>& places, int chosen, const std::function<void(int)>& choose)
{
    m_choosePlace = choose;
    m_groups.clear();
    std::vector<ShownPlace> now;
    if (m_card && m_card->metres > 0.0)
        for (const SpawnPlace& place : places)
        {
            ShownPlace one;
            one.left = part(m_card->across(place.x));
            one.top = part(m_card->down(place.z));
            one.chosen = place.group == chosen;
            one.open = place.open;
            one.leader = place.leader;
            now.push_back(one);
            m_groups.push_back(place.group);
        }
    bool same = now.size() == m_places.size();
    for (std::size_t i = 0; same && i < now.size(); ++i)
        same = now[i].left == m_places[i].left && now[i].top == m_places[i].top && now[i].chosen == m_places[i].chosen
            && now[i].open == m_places[i].open && now[i].leader == m_places[i].leader;
    if (same)
        return;
    m_places.swap(now);
    m_model.DirtyVariable("cardPlaces");
}

void Card::readPhotos()
{
    if (m_tab != 2 || !m_card || m_photos.size() >= m_card->photos.size())
        return;
    m_photoFiles.push_back(m_card->photos[m_photos.size()]);
    ShownPhoto photo;
    photo.image = image(m_photoFiles.back(), "cover");
    photo.number = std::to_string(m_photoFiles.size());
    m_photos.push_back(photo);
    m_model.DirtyVariable("cardPhotos");
}

void Card::letPhotosGo()
{
    look(-1);
    if (m_photos.empty())
        return;
    m_photos.clear();
    m_model.DirtyVariable("cardPhotos");
    m_gone.insert(m_gone.end(), m_photoFiles.begin(), m_photoFiles.end());
    m_photoFiles.clear();
}

void Card::look(int photo)
{
    if (photo >= static_cast<int>(m_photos.size()))
        photo = -1;
    m_photo = photo;
    for (std::size_t i = 0; i < m_photos.size(); ++i)
        m_photos[i].chosen = static_cast<int>(i) == photo;
    m_model.DirtyVariable("cardPhotos");
    put(m_looking, photo >= 0, "cardLooking");
    if (photo >= 0 && m_card)
        put(m_photoTold, Rml::String(m_card->title + "  \xC2\xB7  " + std::to_string(photo + 1) + " / " + std::to_string(m_card->photos.size())), "cardPhotoTold");
}

bool Card::back()
{
    if (m_looking)
        look(-1);
    else if (m_full)
        fullScreen(false);
    else
        return false;
    return true;
}

bool Card::step(int by)
{
    const int count = static_cast<int>(m_photos.size());
    if (!m_looking || count < 1)
        return false;
    m_game.sound("buttonPress");
    look((m_photo + by + count) % count);
    return true;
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
    m_toZoom = std::min(most(), 1.0 / side);
    m_toX = (low[0] + high[0]) / 2.0 - 0.5 * m_wide / m_toZoom;
    m_toY = (low[1] + high[1]) / 2.0 - 0.5 * m_high / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
}

void Card::goToFlag(const CardFlag& flag)
{
    double side = std::max(0.24, 2.5 * std::max(flag.reach[2], flag.reach[3]));
    for (const CardSpot& spot : m_card->spots)
        if (spot.flag == m_pick && std::fabs(spot.x - flag.x) < 0.2 && std::fabs(spot.y - flag.y) < 0.2)       // not the boats of the other shore
            side = std::max(side, 4.6 * std::max(std::fabs(spot.x - flag.x), std::fabs(spot.y - flag.y)));
    side = std::min(1.0, side);
    m_toZoom = std::min(most(), 1.0 / side);
    m_toX = flag.x - (m_pickedLeft ? 0.76 : 0.24) * m_wide / m_toZoom;
    m_toY = flag.y - 0.5 * m_high / m_toZoom;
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
    bool never = false;
    bool mayLose = false;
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
        never = never || comesOnce(one.soonest);
        const std::string delay = comesOnce(one.soonest) ? std::string() : delayOf(one.soonest, one.latest, std::string());
        if (!delay.empty() && shows(Delays))
            delays += (delays.empty() ? "" : ", ") + delay;
        for (const int flag : one.flags)
            if ((one.later || one.held) && flag >= 0 && flag < static_cast<int>(m_card->flags.size()))
                flags += (flags.empty() ? "" : ", ") + m_card->flags[flag].name;
        mayLose = mayLose || one.held;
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
            const double x = (spot.x - m_x) * m_zoom / m_wide, y = (spot.y - m_y) * m_zoom / m_high;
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
        put(m_toldMore, Rml::String(!delays.empty() ? m_text("card.back") + " " + delays : never ? m_text("card.never") : std::string()), "cardToldMore");
        put(m_toldTake, Rml::String(flags.empty() ? std::string() : m_text(mayLose ? "card.mayLose" : "card.take") + " " + flags), "cardToldTake");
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
            shown.delay = shows(Delays) ? delayOf(vehicle.soonest, vehicle.latest, m_text("card.once")) : std::string();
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

double Card::least() const { return m_full && m_card && m_card->zoom > 1.0 ? 1.0 / m_card->zoom : 1.0; }

// What is seen stays inside the frame, on the whole screen inside the ground of the level. What is smaller than the plan is in its middle.
void Card::within(double zoom, double& x, double& y) const
{
    const bool ground = m_full && m_card && m_card->zoom > 0.0;
    const double begins[] = { ground ? std::min(0.0, m_card->left) : 0.0, ground ? std::min(0.0, m_card->top) : 0.0 };
    const double ends[] = { ground ? std::max(1.0, m_card->left + m_card->zoom) : 1.0, ground ? std::max(1.0, m_card->top + m_card->zoom) : 1.0 };
    const double seen[] = { m_wide / zoom, m_high / zoom };
    double* const at[] = { &x, &y };
    for (int i = 0; i < 2; ++i)
        *at[i] = seen[i] >= ends[i] - begins[i] ? (begins[i] + ends[i] - seen[i]) / 2.0 : std::max(begins[i], std::min(ends[i] - seen[i], *at[i]));
}

void Card::measure()
{
    Rml::Element* const plan = element("cardMap");
    const Rml::Vector2f size = plan ? plan->GetBox().GetSize() : Rml::Vector2f();
    const float side = std::min(size.x, size.y);
    if (side <= 0.0f)
        return;
    const double wide = size.x / side, high = size.y / side;
    if (std::fabs(wide - m_wide) + std::fabs(high - m_high) >= 0.001)
    {
        // The middle of what is seen stays there.
        m_x += (m_wide - wide) / 2.0 / m_zoom;
        m_toX += (m_wide - wide) / 2.0 / m_toZoom;
        m_y += (m_high - high) / 2.0 / m_zoom;
        m_toY += (m_high - high) / 2.0 / m_toZoom;
        m_wide = wide;
        m_high = high;
        within(m_toZoom, m_toX, m_toY);
        place();
    }
    const bool pulled = m_held || m_glideX != 0.0 || m_glideY != 0.0;           // it settles once it is let go
    const bool seen = m_toZoom == m_namesZoom && m_toX == m_namesX && m_toY == m_namesY;
    if (m_named && !m_flags.empty() && (!m_namesSettled || size != m_namesFor || (!seen && !pulled)))
        settleNames(*plan, size);
}

// A number of the rulers is there whole or not at all, as a vehicle of a strip is.
void Card::trimRulers()
{
    for (int way = 0; way < 2; ++way)
    {
        Rml::Element* const ruler = element(way ? "cardUp" : "cardAcross");
        Rml::Element* const axis = ruler ? ruler->GetFirstChild() : nullptr;
        if (!axis)
            continue;
        const Rml::Vector2f from = ruler->GetAbsoluteOffset(Rml::BoxArea::Padding);
        const float begins = way ? from.y : from.x, ends = begins + (way ? ruler->GetClientHeight() : ruler->GetClientWidth());
        for (int i = 0; i < axis->GetNumChildren(); ++i)
        {
            Rml::Element* const one = axis->GetChild(i);
            if (!one->IsClassSet("cardMetres") || !one->IsVisible())
                continue;
            const Rml::Vector2f at = one->GetAbsoluteOffset(Rml::BoxArea::Border);
            const float middle = way ? at.y + one->GetOffsetHeight() / 2.0f : at.x + one->GetOffsetWidth() / 2.0f;
            const float half = way ? one->GetComputedValues().font_size() * 0.45f
                                   : Rml::ElementUtilities::GetStringWidth(one, one->GetInnerRML()) / 2.0f;
            one->SetClass("cut", middle - half < begins - 1.0f || middle + half > ends + 1.0f);
        }
    }
}

// The names of the flags that are seen, as what is seen will be: none is cut at the edge of the frame. `size` is that of the frame.
void Card::settleNames(Rml::Element& plan, const Rml::Vector2f& size)
{
    Rml::Element* const name = plan.QuerySelector(".cardName");
    if (!name || !m_card)
        return;                                 // not on the page yet, or not wanted
    const double side = std::min(size.x, size.y) * m_toZoom, dp = m_context.GetDensityIndependentPixelRatio();
    const double tall = name->GetComputedValues().line_height().value;
    struct Taken { double x0, y0, x1, y1; };
    std::vector<Taken> taken;                   // by the names before
    bool changed = false;
    for (std::size_t i = 0; i < m_flags.size() && i < m_card->flags.size(); ++i)
    {
        const double all = Rml::ElementUtilities::GetStringWidth(name, m_flags[i].name), room = 160.0 * dp;      // .cardName is no wider
        const double half = std::min(all, room) / 2.0 + 5.0 * dp, lines = std::ceil(all / room);
        const double at = (m_card->flags[i].x - m_toX) * side, down = (m_card->flags[i].y - m_toY) * side;
        const double by = std::max(0.0, half - at) - std::max(0.0, at + half - size.x);
        const Rml::String shift = std::to_string(static_cast<int>(by)) + "px";
        const bool away = at < 0.0 || down < 0.0 || at > size.x || down > size.y;
        const auto words = [&](bool over) {         // as .cardName has it: below its flag, or over it
            const double top = over ? down - 22.0 * dp - lines * tall : down + 8.0 * dp;
            return Taken{ at + by - half + 5.0 * dp, top, at + by + half - 5.0 * dp, top + lines * tall };
        };
        const auto free = [&taken](const Taken& one) {
            return std::none_of(taken.begin(), taken.end(), [&one](const Taken& other) {
                return one.x0 < other.x1 + 2.0 && other.x0 < one.x1 + 2.0 && one.y0 < other.y1 - 1.0 && other.y0 < one.y1 - 1.0;
            });
        };
        const bool above = words(false).y1 + 4.0 * dp > size.y || (!away && !free(words(false)) && words(true).y0 > 0.0 && free(words(true)));
        const bool crowded = !away && !free(words(above));
        if (!away && !crowded)
            taken.push_back(words(above));
        changed = changed || (shift != m_flags[i].shift && !away) || above != m_flags[i].above || away != m_flags[i].away || crowded != m_flags[i].crowded;
        m_flags[i].crowded = crowded;
        m_flags[i].shift = shift;
        m_flags[i].above = above;
        m_flags[i].away = away;
    }
    if (changed)
        m_model.DirtyVariable("cardFlags");
    m_namesSettled = true;
    m_namesFor = size;
    m_namesZoom = m_toZoom;
    m_namesX = m_toX;
    m_namesY = m_toY;
}

// By equal parts of the ground that is seen, so that the point which was zoomed to stays below the pointer on the way.
void Card::move(double seconds)
{
    readPhotos();
    measure();
    slide(seconds);
    trimRulers();
    if (!m_held && (m_glideX != 0.0 || m_glideY != 0.0))
    {
        m_toX += m_glideX * seconds;
        m_toY += m_glideY * seconds;
        within(m_toZoom, m_toX, m_toY);
        m_x = m_toX;
        m_y = m_toY;
        const double left = std::exp(-6.0 * seconds);
        m_glideX = std::fabs(m_glideX) * m_zoom < 0.02 ? 0.0 : m_glideX * left;
        m_glideY = std::fabs(m_glideY) * m_zoom < 0.02 ? 0.0 : m_glideY * left;
        place();
    }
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
    put(m_zoomed, m_zoom > 1.001 || (m_full && m_card && m_card->zoom > 1.2), "cardZoomed");
    char times[16];
    std::snprintf(times, sizeof(times), m_zoom < 1.05 || std::fabs(m_zoom - std::floor(m_zoom + 0.5)) < 0.05 ? "%.0f" : "%.1f", m_zoom);
    put(m_times, Rml::String(times), "cardTimes");
    put(m_origin, Rml::String(m_x > 0.0 || m_y > 0.0 || m_full ? "m" : "0 m"), "cardOrigin");
    put(m_sheetWidth, part(m_zoom / m_wide), "sheetWidth");
    put(m_sheetHeight, part(m_zoom / m_high), "sheetHeight");
    put(m_sheetLeft, part(-m_x * m_zoom / m_wide), "sheetLeft");
    put(m_sheetTop, part(-m_y * m_zoom / m_high), "sheetTop");
    if (!m_card || m_card->zoom <= 0.0)
        return;
    put(m_seenWidth, part(m_wide / m_zoom / m_card->zoom), "seenWidth");
    put(m_seenHeight, part(m_high / m_zoom / m_card->zoom), "seenHeight");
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
    x *= m_wide;
    y *= m_high;
    const double under[] = { m_toX + x / m_toZoom, m_toY + y / m_toZoom };
    m_toZoom = std::max(least(), std::min(most(), m_toZoom * times));
    m_toX = under[0] - x / m_toZoom;
    m_toY = under[1] - y / m_toZoom;
    m_glideX = m_glideY = 0.0;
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
    const double side = std::min(size.x, size.y), before[] = { m_toX, m_toY };
    m_toX -= (x - m_fromX) / side / m_toZoom;
    m_toY -= (y - m_fromY) / side / m_toZoom;
    m_fromX = x;
    m_fromY = y;
    within(m_toZoom, m_toX, m_toY);
    m_x = m_toX;                                // it stays below the hand
    m_y = m_toY;
    m_zoom = m_toZoom;
    // How fast the hand is, over a few messages of the mouse: a single one can come alone or together with the next.
    const double now = Rml::GetSystemInterface()->GetElapsedTime(), passed = now - m_pulled;
    if (m_pulled > 0.0 && passed > 0.0 && passed < 0.1)
    {
        const double share = 1.0 - std::exp(-passed / 0.03);
        m_glideX += ((m_toX - before[0]) / passed - m_glideX) * share;
        m_glideY += ((m_toY - before[1]) / passed - m_glideY) * share;
        m_pulled = now;
    }
    else if (passed >= 0.1)
    {
        m_glideX = m_glideY = 0.0;
        m_pulled = now;
    }
    place();
}

} // namespace modernmenu
#endif // BF2_MODERN_MENU_UI
