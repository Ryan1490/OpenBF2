// [CHOSEN, not recovered] See ModernMenuCard.h and docs/modern-menu.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuCard.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace modernmenu {

using dice::hfe::pages::contents;

namespace {

const char* const kLayers[] = { "hatching", "grid", "names", "inset", "vehicles", "light", "later", "assets", "guns", "delays", "poles", "reach", "people",
                                  "stock", "orders", "soldiers", "rides", "enemies", "cross", "air", "ways", "feed" };     // Card::Layer
const char* const kStrips[] = { "cardStrip0", "cardStrip1", "cardStrip2" };

// "001" of "map.reach.levels" or "chief.reach.levels": how one press on each of the three buttons sets it. Only what counts, as usual, everything.
char levelOf(bool chief, const std::string& layer, int level)
{
    const std::string how = chief ? contents().word("chief." + layer + ".levels") : contents().word("map." + layer + ".levels");
    return level < static_cast<int>(how.size()) ? how[level] : '0';
}

Rml::String part(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f%%", value * 100.0);
    return text;
}

std::string lowered(std::string text)
{
    for (char& letter : text)
        letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
    return text;
}

Rml::String times(double size)
{
    char text[32];
    std::snprintf(text, sizeof(text), "scale( %.3f )", size);
    return size > 0.999 && size < 1.001 ? "none" : text;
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
    if (auto thing = model.RegisterStruct<ShownThing>())
    {
        thing.RegisterMember("icon", &ShownThing::icon);
        thing.RegisterMember("count", &ShownThing::count);
    }
    model.RegisterArray<std::vector<ShownThing>>();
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
        flag.RegisterMember("nation", &ShownFlag::nation);
        flag.RegisterMember("cloth", &ShownFlag::cloth);
        flag.RegisterMember("waves", &ShownFlag::waves);
        flag.RegisterMember("base", &ShownFlag::base);
        flag.RegisterMember("weight", &ShownFlag::weight);
        flag.RegisterMember("grown", &ShownFlag::grown);
        flag.RegisterMember("tagLeft", &ShownFlag::tagLeft);
        flag.RegisterMember("tagTop", &ShownFlag::tagTop);
        flag.RegisterMember("place", &ShownFlag::place);
        flag.RegisterMember("at", &ShownFlag::at);
        flag.RegisterMember("things", &ShownFlag::things);
        flag.RegisterMember("bare", &ShownFlag::bare);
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
        choice.RegisterMember("three", &ShownChoice::three);
        choice.RegisterMember("head", &ShownChoice::head);
        choice.RegisterMember("how", &ShownChoice::how);
        choice.RegisterMember("never", &ShownChoice::never);
        choice.RegisterMember("near", &ShownChoice::closeBy);
        choice.RegisterMember("always", &ShownChoice::always);
    }
    model.RegisterArray<std::vector<ShownChoice>>();
    if (auto role = model.RegisterStruct<ShownRole>())
    {
        role.RegisterMember("icon", &ShownRole::icon);
        role.RegisterMember("count", &ShownRole::count);
        role.RegisterMember("on", &ShownRole::on);
    }
    model.RegisterArray<std::vector<ShownRole>>();
    model.Bind("cardClasses", &m_classes);
    model.Bind("cardRides", &m_rides);
    model.Bind("cardOnly", &m_onlyTold);
    // Which of them, or none; a second press lets it go.
    model.BindEventCallback("cardRole", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();
        const int at = told.empty() ? -1 : told[0].Get<int>() + (told.size() > 1 && told[1].Get<bool>() ? static_cast<int>(m_classes.size()) : 0);
        m_game.say("press");
        if (at < 0)
            m_only.clear();
        else if (at < static_cast<int>(m_roles.size()) && !m_only.erase(m_roles[at].id))
            m_only.insert(m_roles[at].id);
        tellRoles();
    });

    if (auto photo = model.RegisterStruct<ShownPhoto>())
    {
        photo.RegisterMember("image", &ShownPhoto::image);
        photo.RegisterMember("number", &ShownPhoto::number);
        photo.RegisterMember("chosen", &ShownPhoto::chosen);
    }
    model.RegisterArray<std::vector<ShownPhoto>>();

    if (auto place = model.RegisterStruct<ShownPlace>())
    {
        place.RegisterMember("chosen", &ShownPlace::chosen);
        place.RegisterMember("open", &ShownPlace::open);
        place.RegisterMember("leader", &ShownPlace::leader);
        place.RegisterMember("icon", &ShownPlace::icon);
        place.RegisterMember("carried", &ShownPlace::carried);
    }
    model.RegisterArray<std::vector<ShownPlace>>();

    model.Bind("cardPlaces", &m_places);
    if (auto person = model.RegisterStruct<ShownPerson>())
    {
        person.RegisterMember("label", &ShownPerson::label);
        person.RegisterMember("kind", &ShownPerson::kind);
        person.RegisterMember("icon", &ShownPerson::icon);
        person.RegisterMember("picked", &ShownPerson::picked);
        person.RegisterMember("lit", &ShownPerson::lit);
        person.RegisterMember("beyond", &ShownPerson::beyond);
        person.RegisterMember("turns", &ShownPerson::turns);
        person.RegisterMember("tone", &ShownPerson::tone);
        person.RegisterMember("colour", &ShownPerson::colour);
        person.RegisterMember("told", &ShownPerson::told);
        person.RegisterMember("aside", &ShownPerson::aside);
        person.RegisterMember("classes", &ShownPerson::classes);
    }
    model.RegisterArray<std::vector<ShownPerson>>();
    model.Bind("cardPeople", &m_people);
    if (auto one = model.RegisterStruct<ShownRing>())
    {
        one.RegisterMember("wide", &ShownRing::wide);
        one.RegisterMember("high", &ShownRing::high);
        one.RegisterMember("label", &ShownRing::label);
        one.RegisterMember("look", &ShownRing::look);
        one.RegisterMember("uv", &ShownRing::uv);
        one.RegisterMember("ground", &ShownRing::ground);
        one.RegisterMember("tint", &ShownRing::tint);
        one.RegisterMember("sign", &ShownRing::sign);
        one.RegisterMember("share", &ShownRing::share);
        one.RegisterMember("frames", &ShownRing::frames);
        one.RegisterMember("rate", &ShownRing::rate);
        one.RegisterMember("hole", &ShownRing::hole);
        one.RegisterMember("atonce", &ShownRing::atonce);
        one.RegisterMember("limit", &ShownRing::limit);
        one.RegisterMember("jam", &ShownRing::jam);
        one.RegisterMember("shield", &ShownRing::shield);
        one.RegisterMember("decoys", &ShownRing::decoys);
        one.RegisterMember("foe", &ShownRing::foe);
        one.RegisterMember("drone", &ShownRing::drone);
        one.RegisterMember("radar", &ShownRing::radar);
        one.RegisterMember("swept", &ShownRing::swept);
        one.RegisterMember("fire", &ShownRing::fire);
        one.RegisterMember("cone", &ShownRing::cone);
        one.RegisterMember("pulse", &ShownRing::pulse);
        one.RegisterMember("steady", &ShownRing::steady);
        one.RegisterMember("land", &ShownRing::land);
        one.RegisterMember("goal", &ShownRing::goal);
        one.RegisterMember("asked", &ShownRing::asked);
        one.RegisterMember("here", &ShownRing::here);
        one.RegisterMember("spot", &ShownRing::spot);
        one.RegisterMember("impact", &ShownRing::impact);
        one.RegisterMember("twin", &ShownRing::twin);
        one.RegisterMember("ship", &ShownRing::ship);
        one.RegisterMember("gone", &ShownRing::gone);
        one.RegisterMember("icon", &ShownRing::icon);
    }
    model.RegisterArray<std::vector<ShownRing>>();
    model.Bind("cardRings", &m_rings);
    model.Bind("cardJammed", &m_jammed);
    model.Bind("cardPlacing", &m_placing);
    model.Bind("cardSweeps", &m_sweeps);
    model.Bind("sweepLeft", &m_sweepLeft);
    model.Bind("sweepTop", &m_sweepTop);
    model.Bind("sweepWide", &m_sweepWide);
    model.Bind("sweepHigh", &m_sweepHigh);
    model.Bind("sweepClasses", &m_sweepClasses);
    model.Bind("cardLinks0", &m_links[0]);
    model.Bind("cardLinks1", &m_links[1]);
    model.Bind("cardLinks2", &m_links[2]);
    model.Bind("cardLinksLit", &m_linksLit);
    model.Bind("cardSnow", &m_snow);
    model.Bind("cardSnows", &m_snows);
    model.Bind("cardSnowAtOnce", &m_snowAtOnce);
    model.Bind("cardAiming", &m_aiming);
    model.Bind("aimLeft", &m_aimLeft);
    model.Bind("aimTop", &m_aimTop);
    model.Bind("aimWide", &m_aimWide);
    model.Bind("aimHigh", &m_aimHigh);
    model.Bind("aimBand", &m_banded);
    model.Bind("aimSpotLeft", &m_aimSpotLeft);
    model.Bind("aimSpotTop", &m_aimSpotTop);
    model.Bind("aimCone", &m_aimCone);
    model.Bind("aimTurn", &m_aimTurn);
    model.Bind("aimTold", &m_aimTold);
    model.Bind("aimAbove", &m_aimAbove);
    model.Bind("aimInside", &m_aimInside);
    model.Bind("cardIsLive", &m_isLive);
    if (auto one = model.RegisterStruct<ShownWay>())
    {
        one.RegisterMember("path", &ShownWay::path);
        one.RegisterMember("left", &ShownWay::left);
        one.RegisterMember("top", &ShownWay::top);
        one.RegisterMember("label", &ShownWay::label);
        one.RegisterMember("colour", &ShownWay::colour);
        one.RegisterMember("step", &ShownWay::step);
        one.RegisterMember("faint", &ShownWay::faint);
        one.RegisterMember("thin", &ShownWay::thin);
        one.RegisterMember("lit", &ShownWay::lit);
        one.RegisterMember("air", &ShownWay::air);
        one.RegisterMember("never", &ShownWay::never);
        one.RegisterMember("plan", &ShownWay::plan);
        one.RegisterMember("marked", &ShownWay::marked);
    }
    model.RegisterArray<std::vector<ShownWay>>();
    model.Bind("cardWays", &m_ways);
    if (auto one = model.RegisterStruct<ShownMark>())
    {
        one.RegisterMember("left", &ShownMark::left);
        one.RegisterMember("top", &ShownMark::top);
        one.RegisterMember("icon", &ShownMark::icon);
        one.RegisterMember("label", &ShownMark::label);
        one.RegisterMember("wide", &ShownMark::wide);
        one.RegisterMember("ringLeft", &ShownMark::ringLeft);
        one.RegisterMember("ringTop", &ShownMark::ringTop);
        one.RegisterMember("step", &ShownMark::step);
        one.RegisterMember("ringed", &ShownMark::ringed);
        one.RegisterMember("faint", &ShownMark::faint);
        one.RegisterMember("air", &ShownMark::air);
        one.RegisterMember("bare", &ShownMark::bare);
    }
    model.RegisterArray<std::vector<ShownMark>>();
    model.Bind("cardMarks", &m_marks);
    model.Bind("cardLive", &m_live);
    model.Bind("cardLegends", &m_legend);
    if (auto one = model.RegisterStruct<ShownFeed>())
    {
        one.RegisterMember("who", &ShownFeed::who);
        one.RegisterMember("whom", &ShownFeed::whom);
        one.RegisterMember("icon", &ShownFeed::icon);
        one.RegisterMember("word", &ShownFeed::word);
        one.RegisterMember("tones", &ShownFeed::tones);
        one.RegisterMember("radio", &ShownFeed::radio);
    }
    model.RegisterArray<std::vector<ShownFeed>>();
    model.Bind("cardFeed", &m_feed);
    model.Bind("cardCrossing", &m_crossing);
    model.Bind("cardNearing", &m_nearing);
    model.Bind("cardTagging", &m_tagging);
    model.Bind("cardClock", &m_clockTold);
    model.Bind("cardHurries", &m_hurries);
    model.Bind("cardTagName", &m_tagName);
    model.Bind("aimSnapped", &m_snapped);
    model.Bind("cardBrief", &m_brief);
    model.Bind("crossBeyond", &m_crossBeyond);
    model.Bind("crossBelow", &m_crossBelow);
    model.Bind("crossLeft", &m_crossLeft);
    model.Bind("crossTop", &m_crossTop);
    model.Bind("crossAcross", &m_crossAcross);
    model.Bind("crossDown", &m_crossDown);
    model.Bind("crossSquare", &m_crossSquare);
    model.Bind("cardTab", &m_tab);
    model.Bind("cardPhotographed", &m_photographed);
    model.Bind("cardPhotos", &m_photos);
    model.Bind("cardLooking", &m_looking);
    model.Bind("cardPhotoTold", &m_photoTold);
    model.Bind("cardOn", &m_on);
    model.Bind("cardChoices", &m_choices);
    model.Bind("cardLevels", &m_levels);
    model.Bind("cardNote", &m_note);
    model.Bind("pickedMore", &m_pickedMore);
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
    model.Bind("cardRuled", &m_ruled);
    model.Bind("cardRed", &m_red);
    model.Bind("cardLongTitle", &m_longTitle);
    model.Bind("cardNear", &m_near);
    model.Bind("cardDetailed", &m_detailed);
    model.Bind("cardGlancing", &m_glancing);
    model.Bind("glanceLeft", &m_glanceLeft);
    model.Bind("glanceTop", &m_glanceTop);
    model.Bind("glanceName", &m_glanceName);
    model.Bind("glanceState", &m_glanceState);
    model.Bind("glanceComes", &m_glanceComes);
    model.Bind("glanceWeighs", &m_glanceWeighs);
    model.Bind("glanceThings", &m_glanceThings);
    for (int side = 0; side < 3; ++side)
    {
        model.Bind("cardHas" + std::to_string(side), &m_has[side]);
        model.Bind("cardFleet" + std::to_string(side), &m_fleet[side]);
    }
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
        m_game.say("tab");
        open(m_tab == 1 ? 0 : 1);
    });
    model.BindEventCallback("cardShow", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int tab = told.empty() ? 0 : told[0].Get<int>();
        if (tab != m_tab)
            m_game.say("tab");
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
        m_game.say("tab");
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
    // A click on the ground lets go of what was pressed, but not the end of a pull.
    model.BindEventCallback("cardPick", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int flag = told.empty() ? -1 : told[0].Get<int>();
        if (flag >= 0)
        {
            if (!m_dragged && pressFlag(flag))
                event.StopPropagation();        // or the ground below would take it back
            return;
        }
        if (!m_dragged && m_press && m_card)
        {
            Rml::Element* const plan = element("cardMap");
            const Rml::Vector2f size = plan ? plan->GetBox().GetSize() : Rml::Vector2f(), corner = plan ? plan->GetAbsoluteOffset(Rml::BoxArea::Content) : Rml::Vector2f();
            if (size.x > 0.0f && size.y > 0.0f && pressedAt((event.GetParameter<float>("mouse_x", 0.0f) - corner.x) / size.x, (event.GetParameter<float>("mouse_y", 0.0f) - corner.y) / size.y, false))
            {
                event.StopPropagation();
                return;
            }
        }
        double x = 0.0, y = 0.0;
        const int near_ = flag < 0 && !m_dragged && pointed(event, x, y) ? markAt(x, y) : -1;
        if (near_ >= 0)                         // a mark is smaller than a hand is steady, and goes on while one aims at it
        {
            event.StopPropagation();
            return pickPerson(near_);
        }
        const int beside = !m_dragged && pointed(event, x, y) ? flagAt(x, y, 9.0) : -1;
        if (beside >= 0 && pressFlag(beside))
            return event.StopPropagation();
        if (m_dragged || !m_picked)
            return;
        event.StopPropagation();
        m_game.say("press");
        m_hover = -1;
        letGo();
    });
    model.BindEventCallback("cardPickVehicle", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int line = told.empty() ? -1 : told[0].Get<int>();
        Rml::Element* const plan = element("cardMap");
        const float wide = plan ? plan->GetBox().GetSize().x : 0.0f;
        event.StopPropagation();
        if (m_dragged || line < 0 || wide <= 0.0f)
            return;
        m_game.say("press");
        const bool again = line == m_pickedLine;
        letGo();
        if (!again)
            pickVehicle(line, (event.GetParameter<float>("mouse_x", 0.0f) - plan->GetAbsoluteOffset(Rml::BoxArea::Content).x) / wide);
    });
    model.BindEventCallback("cardPickPerson", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int place = told.empty() ? -1 : told[0].Get<int>();
        event.StopPropagation();
        // Whoever stands at a flag stood before it: nobody could press it while it was fought for. The next press there means him.
        double x = 0.0, y = 0.0;
        const int flag = !m_dragged && pointed(event, x, y) ? flagAt(x, y) : -1;
        if (flag >= 0 && flag != m_pick && pressFlag(flag))
            return;
        if (!m_dragged && m_press && place >= 0 && place < static_cast<int>(m_persons.size()) && m_press(m_persons[place].x, m_persons[place].z, false))
            return;
        if (!m_dragged)
            pickPerson(place);
    });
    model.BindEventCallback("cardHover", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_hover = told.empty() ? -1 : told[0].Get<int>();
        m_hoverFor = 0.0;
    });
    model.BindEventCallback("cardCross", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) { cross(event); });
    model.BindEventCallback("cardCrossGone", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_pointed = false;
        nears();
        put(m_aiming, false, "cardAiming"); put(m_crossing, false, "cardCrossing"); });
    model.BindEventCallback("cardLegend", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        event.StopPropagation();
        put(m_legend, !m_legend, "cardLegends");
    });
    model.BindEventCallback("cardStep", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("press");
        const double times = told.empty() ? 0.0 : told[0].Get<float>();
        if (times > 0.0)
            closer(0.5, 0.5, times);
        else
            whole();                            // 0: all of it again
    });
    model.BindEventCallback("cardFullScreen", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        event.StopPropagation();
        m_game.say("open");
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
        m_game.say("open");
        put(m_choosing, !m_choosing, "cardChoosing");
    });
    model.BindEventCallback("cardToggle", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();                // one of three lies in a line that is pressed as a whole where there are two: that turned it over again
        if (told.empty())
            return;
        const std::string setting = told[0].Get<Rml::String>();
        if (setting.empty())
            return;
                                        // show() sees it before the next frame
        m_game.showOnCard(setting, told.size() > 1 ? told[1].Get<Rml::String>() : m_game.cardShows(setting) == "1" ? "0" : "1");
    });
    model.BindEventCallback("cardLevel", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int level = told.empty() ? -1 : told[0].Get<int>();
        if (level < 0 || level > 2)
            return;
        m_game.say("press");
        for (const std::string& kind : contents().between(m_chief ? "chief." : "map.", ".levels"))
            m_game.showOnCard((m_chief ? "chief." : "card.") + kind, std::string(1, levelOf(m_chief, kind, level)));
    });
    model.BindEventCallback("cardDrag", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        double x, z;
        if (m_drawing && m_draw && metresAt(event, x, z))
        {
            m_dragged = true;
            m_draw(1, x, z);
        }
        else if (!m_drawing)
            drag(event);
    });
    model.BindEventCallback("cardHold", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        if (event.GetParameter<int>("button", 0) == 1)
        {
            double x, y;
            if (pointed(event, x, y))
                pressedAt(x, y, true);
            return;
        }
        m_fromX = event.GetParameter<float>("mouse_x", 0.0f);
        m_fromY = event.GetParameter<float>("mouse_y", 0.0f);
        m_dragged = false;
        double x, z;
        if (m_draw && metresAt(event, x, z) && (!m_drawFrom || m_drawFrom(x, z)))
        {
            m_drawing = true;
            m_lastX = x;
            m_lastZ = z;
            m_draw(0, x, z);
            return;
        }
        m_held = true;
        m_glideX = m_glideY = 0.0;              // a hand on it stops it
        m_pulled = 0.0;
    });
    model.BindEventCallback("cardLetGo", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        if (m_drawing)
        {
            double x = m_lastX, z = m_lastZ;
            metresAt(event, x, z);
            m_drawing = false;
            if (m_draw)
                m_draw(2, x, z);
            return;
        }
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
    for (int one = 0; one < LayerCount; ++one)
    {
        const std::string setting = settingOf(static_cast<Layer>(one)), how = setting.empty() ? "1" : m_game.cardShows(setting);
        options += how.empty() ? '0' : how[0];
    }
    options += m_chief ? 'c' : ' ';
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
        m_pick = m_pickedLine = m_hover = m_glanced = -1;
        put(m_glancing, false, "cardGlancing");
        m_who.clear();
        for (Strip& strip : m_strips)
            strip.to = 0.0;
    }
    m_gone.swap(m_images);
    if (card)
    {
        std::string outside = card->hatching;
        const std::string stripes = "@hatching/";
        if (!shows(Hatching) && outside.find(stripes) != std::string::npos)
            outside.replace(outside.find(stripes), stripes.size(), "@outside/");
        m_images.push_back(card->ground);
        m_images.push_back(outside);
        // A map that is wider than high, and one on the whole screen, shows more of the ground than the square of the card: the squares beside it are hatched, too.
        m_tiles.clear();
        for (int place = 0; place < 9 && card->zoom > 1.02 && outside.size() > 4; ++place)
        {
            const int east = place % 3 - 1, south = place / 3 - 1;
            const double size = 1.0 / card->zoom, left = (east - card->left) * size, top = (south - card->top) * size;
            if ((!east && !south) || left > 0.98 || top > 0.98 || left + size < 0.02 || top + size < 0.02)
                continue;
            m_images.push_back(outside.substr(0, outside.size() - 4) + "." + std::to_string(east) + "." + std::to_string(south) + ".tga");
            m_tiles.push_back({ part(left), part(top), image(m_images.back(), "fill") });
        }
        put(m_tileSize, part(card->zoom > 0.0 ? 1.0 / card->zoom : 1.0), "tileSize");
        m_model.DirtyVariable("cardTiles");
        put(m_hatching, image(outside, "fill"), "cardHatching");
        fill(*card);
        place();
        const int line = m_line, flag = m_pick;
        m_line = -2;
        point(other || line >= static_cast<int>(card->vehicles.size()) ? -1 : line, false);
        pick(flag);
    }
}

void Card::chiefs(bool on)
{
    if (on == m_chief)
        return;
    m_chief = on;
    m_options.clear();                          // show() reads them anew
}

void Card::tells(const std::vector<std::pair<std::string, std::string>>& facts)
{
    bool same = facts.size() == m_pickedMore.size();
    for (std::size_t i = 0; same && i < facts.size(); ++i)
        same = facts[i].first == m_pickedMore[i].label && facts[i].second == m_pickedMore[i].value;
    if (same)
        return;
    m_pickedMore.clear();
    for (const std::pair<std::string, std::string>& one : facts)
        m_pickedMore.push_back({ one.first, one.second });
    m_model.DirtyVariable("pickedMore");
}

std::string Card::settingOf(Layer layer) const
{
    const bool his = m_chief && contents().has(std::string("chief.") + kLayers[layer] + ".levels");
    return !his && layer >= Stock && layer != Air && layer != Ways && layer != Feed ? std::string() : std::string(his ? "chief." : "card.") + kLayers[layer];
}

void Card::choices()
{
    m_choices.clear();
    const auto head = [this](const char* name) {
        ShownChoice one;
        one.head = true;
        one.label = m_text(name);
        m_choices.push_back(one);
    };
    const auto add = [this](const std::string& name) {
        const Layer layer = static_cast<Layer>(std::find(std::begin(kLayers), std::end(kLayers), name) - std::begin(kLayers));
        if (layer >= LayerCount || (!m_chief && !m_live && (layer == People || layer == Air || layer == Ways || layer == Feed)))        // before a match there is nobody
            return;
        ShownChoice one;
        const std::string setting = settingOf(layer);
        one.name = setting;
        const std::string live = setting + ".live", meant = m_live ? m_text(live) : live;     // in a match it can be something else than on the card of a level
        one.label = meant == live ? m_text(setting) : meant;
        one.how = howOf(layer) - '0';
        one.on = howOf(layer) == '1';
        one.three = setting.compare(0, 6, "chief.") == 0;
        if (one.three)
        {
            one.never = m_text(setting + "=0");
            one.closeBy = m_text(setting + "=2");
            one.always = m_text(setting + "=1");
        }
        m_choices.push_back(one);
    };
    if (m_chief)
    {
        for (const std::string& one : contents().list("chief.choices"))
            add(one);
        if (!contents().list("chief.atPlaces").empty())
            head("card.atPlaces");
        for (const std::string& one : contents().list("chief.atPlaces"))
            add(one);
        if (!contents().list("chief.ground").empty())
            head("card.ground");
        for (const std::string& one : contents().list("chief.ground"))
            add(one);
    }
    else
        for (const std::string& one : contents().list(m_live && !contents().list("map.liveChoices").empty() ? "map.liveChoices" : "map.choices"))
            add(one);
    m_model.DirtyVariable("cardChoices");
    m_levels.clear();
    const std::vector<std::string> all = contents().between(m_chief ? "chief." : "map.", ".levels");
    for (int level = 0; level < 3; ++level)
    {
        ShownChoice one;
        one.label = m_text("card.level" + std::to_string(level));
        one.on = std::all_of(all.begin(), all.end(), [&](const std::string& each) {
            const std::size_t layer = std::find(std::begin(kLayers), std::end(kLayers), each) - std::begin(kLayers);
            return layer >= LayerCount || howOf(static_cast<Layer>(layer)) == levelOf(m_chief, each, level);
        });
        m_levels.push_back(one);
    }
    m_model.DirtyVariable("cardLevels");
    put(m_note, Rml::String(m_text(m_chief ? "chief.note" : "card.note")), "cardNote");
}

void Card::lay()
{
    put(m_named, shows(Names), "cardNamed");
    put(m_reaching, shows(Reach), "cardReaching");
    m_namesSettled = false;
}

// As soon as there is room for it, and on the map of a commander as he has it; until the map is so close that each of it is shown where it stands.
bool Card::stocked() const
{
    const double size = m_side * m_toZoom;
    return size < contents().number("map.standsFrom") && (m_chief ? shows(Stock) : size >= contents().number("map.stockFrom"));
}

void Card::fill(const MapCard& card)
{
    put(m_poled, shows(Poles), "cardPoled");
    choices();
    lay();
    put(m_title, Rml::String(card.title), "cardTitle");
    put(m_longTitle, std::count_if(card.title.begin(), card.title.end(), [](char letter) { return (letter & 0xC0) != 0x80; }) > 19, "cardLongTitle");
    put(m_kind, Rml::String(m_text(card.mode) + (card.size ? "  \xC2\xB7  " + std::to_string(card.size) + " " + m_text("load.players") : std::string())), "cardKind");
    put(m_ground, image(card.ground, card.zoom > 0.0 ? "fill" : "cover"), "cardGround");
    put(m_hatched, !card.hatching.empty(), "cardHatched");
    put(m_delaying, shows(Delays), "cardDelaying");         // its column stays where a vehicle has none: the numbers are below each other
    put(m_groundSize, part(card.zoom > 0.0 ? card.zoom : 1.0), "groundSize");
    put(m_groundLeft, part(card.left), "groundLeft");
    put(m_groundTop, part(card.top), "groundTop");

    int held[3] = { 0, 0, 0 };
    std::string icons[3];                       // of a flag that can be taken, or else of a base
    if (m_sidesOf != card.title)                // another level
    {
        m_sides.clear();
        m_tags.clear();
    }
    m_sidesOf = card.title;
    m_flags.clear();
    m_namesSettled = false;
    int fleet[3] = { 0, 0, 0 };
    // All of them of one kind: a map on which the flags of one side wave and those of the other do not looks like a mistake.
    const bool waving = waves("neutral") && waves(card.team[0]) && waves(card.team[1]);
    for (const CardFlag& flag : card.flags)
    {
        ShownFlag shown;
        shown.waves = waving;
        shown.base = flag.base && flag.team != 0;
        shown.weight = flag.weight;
        shown.cloth = !waving ? Rml::String("none") : Rml::String("image( \"page:/images/flags/" + lowered(flag.team ? card.team[flag.team - 1] : std::string("neutral")) + ".png\" fill )");
        shown.name = shortName(flag.name);              // all of it is in the box about the flag
        // The canton of a flag is on its left: that stays in the round mark.
        shown.nation = flag.team && !card.banner[flag.team - 1].empty() ? "image( \"" + card.banner[flag.team - 1] + "\" cover 20% center )"
                                                                         : "image( \"page:/images/neutral.png\" cover center center )";
        const int at = static_cast<int>(&flag - card.flags.data());
        for (const std::pair<int, int>& one : standsAt(at, true))       // how many there are does not hang on what is drawn
            fleet[flag.team] += one.second;
        std::vector<std::string> kinds;                 // two jeeps of different makes look alike at this size
        for (const std::pair<int, int>& one : standsAt(at, m_chief))
        {
            const CardVehicle& vehicle = card.vehicles[one.first];
            const std::string kind = vehicle.kind.empty() ? vehicle.icon : vehicle.kind;
            const std::size_t same = std::find(kinds.begin(), kinds.end(), kind) - kinds.begin();
            if (same < kinds.size())
                shown.things[same].count = std::to_string(std::atoi(shown.things[same].count.c_str()) + one.second);
            else if (static_cast<int>(kinds.size()) < contents().whole("map.things"))
            {
                kinds.push_back(kind);
                shown.things.push_back({ image(vehicle.icon, "contain"), std::to_string(one.second) });
            }
        }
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
        if (m_flags.size() < m_sides.size() && m_sides[m_flags.size()] >= 0)
            shown.at = m_sides[m_flags.size()];
        if (m_flags.size() < m_tags.size() && !m_tags[m_flags.size()].first.empty())
        {
            shown.tagLeft = m_tags[m_flags.size()].first;
            shown.tagTop = m_tags[m_flags.size()].second;
        }
        shown.grown = times(grownBy(shown));
        m_flags.push_back(shown);
        ++held[flag.team];
        if (icons[flag.team].empty() || !flag.base)
            icons[flag.team] = flag.icon;
    }
    m_model.DirtyVariable("cardFlags");
    for (const CardSpot& spot : card.spots)     // on a ship or at no flag
        if (spot.flag < 0 && !spot.later && spot.sort == Driven && spot.team > 0 && spot.team < 3)
            ++fleet[spot.team];
    for (int side = 0; side < 3; ++side)
    {
        const auto counted = [this](const char* one, const char* many, int count) {
            std::string text = m_text(count == 1 ? one : many);
            if (text.find('#') != std::string::npos)
                text.replace(text.find('#'), 1, std::to_string(count));
            return Rml::String(text);
        };
        const std::string number = std::to_string(side);
        put(m_has[side], card.flags.empty() ? Rml::String() : counted("card.flag", "card.flags", held[side]), ("cardHas" + number).c_str());
        put(m_fleet[side], side && !card.vehicles.empty() ? counted("card.fleetOne", "card.fleet", fleet[side]) : Rml::String(), ("cardFleet" + number).c_str());
    }
    put(m_free, held[0] ? Rml::String(std::to_string(held[0])) : Rml::String(), "cardFree");
    put(m_freeIcon, image(icons[0], "contain"), "cardFreeIcon");
    int below[2] = { 0, 0 };                    // flags in the lower corners: the small map goes where there are fewer
    for (const CardFlag& flag : card.flags)
        if (flag.y > 0.7 && (flag.x < 0.3 || flag.x > 0.7))
            ++below[flag.x > 0.7];
    put(m_insetLeft, below[0] < below[1], "cardInsetLeft");
    m_spots.clear();
    Rml::String links[3];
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
        // In the match the vehicles and the weapons themselves are on it, where they stand now and as they stand there: Empty. The files say what may come to a place, one thing for
        // either side: the sign of a missile stood over a boat, and did not turn with it.
        const bool wanted = !m_live && shows(spot.sort == Asset ? Assets : spot.sort == Gun ? Guns : spot.heavy ? Vehicles : Light);
        shown.heavy = wanted && !spot.quiet && (shows(Later) || !spot.later);
        m_spots.push_back(shown);
        if (shown.heavy && spot.flag >= 0 && spot.flag < static_cast<int>(card.flags.size()))
        {
            const CardFlag& flag = card.flags[spot.flag];
            char text[80];
            std::snprintf(text, sizeof text, "%.5f %.5f %.5f %.5f ", spot.x, spot.y, flag.x, flag.y);
            links[flag.team < 1 || flag.team > 2 ? 0 : flag.team] += text;
        }
    }
    for (int side = 0; side < 3; ++side)
        put(m_links[side], links[side], side == 0 ? "cardLinks0" : side == 1 ? "cardLinks1" : "cardLinks2");
    m_model.DirtyVariable("cardSpots");

    // Squares of a round number of metres, five to ten in a row.
    m_columns.clear();
    m_rows.clear();
    double square = 50.0;
    for (const double one : { 50.0, 100.0, 200.0, 250.0, 500.0, 1000.0 })
        if (card.metres / one >= 4.5)
            square = one;
    put(m_ruled, card.metres > 0.0, "cardRuled");
    put(m_gridded, shows(Grid) && card.metres > 0.0, "cardGridded");
    const int each = card.metres / square > 5.5 ? 2 : 1;        // few numbers on the rulers
    m_square = square;
    for (int i = 0; card.metres > 0.0 && i * square < card.metres; ++i)
    {
        ShownLine line;
        line.place = part(i * square / card.metres);
        line.middle = part((i + 0.5) * square / card.metres);
        line.metres = i && i % each == 0 && i * square < 0.955 * card.metres ? std::to_string(static_cast<int>(i * square)) : std::string();     // or the edge cuts it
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

void Card::rests()
{
    // What was going to fade away would stay for ever, for the next page tells nothing of it.
    m_rings.clear();
    m_ringGlides.clear();
    m_goneAt.clear();
    m_model.DirtyVariable("cardRings");
    whole();
    m_zoom = m_toZoom;
    m_x = m_toX;
    m_y = m_toY;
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

// Below the foot of the flag, or to the left of it where its name stands below; the next ones on both sides of the first.
void Card::beside(double& x, double& y, std::vector<int>& there) const
{
    const double scale = m_side * m_zoom, away = 20.0;
    if (!m_card || !m_poled || scale <= 0.0)
        return;
    for (std::size_t i = 0; i < m_card->flags.size() && i < there.size(); ++i)
    {
        const CardFlag& flag = m_card->flags[i];
        const double wide = (x - flag.x) * scale, high = (y - flag.y) * scale;
        if (wide * wide + high * high >= away * away)
            continue;
        const int number = there[i]++;
        const double turn = 0.95 * ((number + 1) / 2) * (number % 2 ? -1.0 : 1.0) + 3.14159265358979 * (m_flags[i].at == 2 ? 1.5 : 1.0);
        x = flag.x + std::sin(turn) * away / scale;
        y = flag.y - std::cos(turn) * away / scale;
        return;
    }
}

// Those at a flag are told by its mark; the others, a leader or an armoured car, have one of their own.
void Card::places(const std::vector<SpawnPlace>& places, int chosen, const std::function<void(int)>& choose)
{
    m_choosePlace = choose;
    m_group = chosen;
    m_groups.clear();
    m_groupsAt.assign(m_flags.size(), std::vector<int>());
    std::vector<ShownPlace> now;
    std::vector<Glide> stands;
    std::vector<int> marks(m_flags.size()), there(m_flags.size());
    if (m_card && m_card->metres > 0.0)
        for (const SpawnPlace& place : places)
        {
            if (place.flag >= 0 && place.flag < static_cast<int>(marks.size()) && !place.leader && m_poled)
            {
                if (!place.open)
                    continue;
                m_groupsAt[place.flag].push_back(place.group);
                marks[place.flag] = std::max(marks[place.flag], place.group == chosen ? 2 : 1);
                continue;
            }
            ShownPlace one;
            double x = m_card->across(place.x), y = m_card->down(place.z);
            beside(x, y, there);
            Glide stand;
            stand.key = std::to_string(place.group);
            stand.to[0] = x;
            stand.to[1] = y;
            if (x == m_card->across(place.x) && y == m_card->down(place.z))     // else it has made room for a flag
            {
                stand.player = place.player;
                stand.thing = place.thing;
            }
            stands.push_back(stand);
            one.chosen = place.group == chosen;
            one.open = place.open;
            one.leader = place.leader;
            one.icon = image(place.icon, "contain");
            one.carried = !place.icon.empty();
            now.push_back(one);
            m_groups.push_back(place.group);
        }
    for (std::size_t i = 0; i < m_flags.size(); ++i)
        if (m_flags[i].place != marks[i])
        {
            m_flags[i].place = marks[i];
            m_flags[i].grown = times(grownBy(m_flags[i]));
            m_namesSettled = false;
            m_model.DirtyVariable("cardFlags");
        }
    glides(m_placeGlides, stands);
    bool same = now.size() == m_places.size();
    for (std::size_t i = 0; same && i < now.size(); ++i)
        same = now[i].chosen == m_places[i].chosen && now[i].open == m_places[i].open && now[i].leader == m_places[i].leader && now[i].icon == m_places[i].icon;
    if (same)
        return;
    m_places.swap(now);
    m_namesSettled = false;
    m_model.DirtyVariable("cardPlaces");
    moveAll();
}

// As on the map of the game (BF2.exe 0x007788B0): blue is his side, green his own squad, red the enemy, and white what nobody has. "map.<whose>" of contents.con.
std::string Card::colourOf(int kind)
{
    return contents().word(kind == CardPerson::Own || kind == CardPerson::Mate || kind == CardPerson::Chosen ? "map.own" : kind == CardPerson::Enemy || kind == CardPerson::EnemyRide ? "map.enemy"
                         : kind == CardPerson::Fall || kind == CardPerson::Wish ? "map.asks" : kind == CardPerson::Empty ? "map.empty" : kind == CardPerson::Landmark ? "map.landmark"
                         : "map.ally");
}

// A mod can still give each of the squads a colour of its own: "squads.colours".
std::string Card::squadColour(int squad, int own)
{
    const std::vector<std::string>& all = contents().list("squads.colours");
    if (squad < 1 || all.empty() || all[0] == "side" || squad == own)
        return colourOf(squad > 0 && squad == own ? CardPerson::Own : CardPerson::Ally);
    return all[static_cast<std::size_t>(squad - 1) % all.size()];
}

void ShownPerson::dress()
{
    // As CardPerson::Kind has them.
    static const char* const kinds[] = { "", " hurt", " chosen", " himself", " order", " ally", " own", " ride", " troop", " troopChosen", " wish", " enemy", " enemyRide", " duty", " fall", " empty", " landmark" };
    static_assert(sizeof(kinds) / sizeof(kinds[0]) == CardPerson::Landmark + 1, "one for each CardPerson::Kind");
    classes = std::string("cardPerson") + (kind >= 0 && kind <= CardPerson::Landmark ? kinds[kind] : "") + (beyond ? " beyond" : "") + (picked ? " picked" : "") + (lit ? " lit" : "")
            + (role ? " role" : "") + (pale ? " pale" : "")
            + (chief ? " chief" : "") + (turns ? " turns" : "") + (tone == 4 ? " idle" : tone == 3 ? " fails" : "");
}

static std::string keyOf(const CardPerson& one) { return !one.key.empty() ? one.key : !one.id.empty() ? one.id : std::to_string(one.kind) + "/" + one.label; }

// Those that the map shows. Everybody keeps the mark of the page that he has, and who comes in takes that of one who has gone: with one row less, all those behind it
// would be written anew.
std::vector<const CardPerson*> Card::inPlace(const std::vector<CardPerson>& people) const
{
    std::vector<const CardPerson*> all, rest;
    for (const CardPerson& one : people)
        if (one.kind == CardPerson::Landmark ? shows(Assets) : one.kind == CardPerson::Empty && !m_chief ? one.lit || shows(one.fixed ? Guns : Vehicles)
            : one.kind < CardPerson::Ally || m_chief || shows(People))
            all.push_back(&one);
    std::map<std::string, std::size_t> before;
    for (std::size_t i = 0; i < m_glides.size(); ++i)
        before.emplace(m_glides[i].key, i);
    std::vector<const CardPerson*> places(all.size(), nullptr);
    for (const CardPerson* const one : all)
    {
        const auto known = before.find(keyOf(*one));
        if (known != before.end() && known->second < places.size() && !places[known->second])
            places[known->second] = one;
        else
            rest.push_back(one);
    }
    std::size_t next = 0;
    for (const CardPerson*& place : places)
        if (!place)
            place = rest[next++];
    return places;
}

void Card::feeds()
{
    std::vector<ShownFeed> now;
    if (m_live && shows(Feed))
        for (const FeedLine& line : m_game.feed())
        {
            ShownFeed one;
            one.who = line.radio ? std::string() : line.who;
            one.whom = line.whom;
            one.icon = line.icon.empty() ? Rml::String("none") : image(line.icon, "contain");
            one.word = spoken(m_text, line.word);
            if (line.radio && !line.who.empty())
                one.word = spoken(m_text, line.who) + (one.word.empty() ? "" : ": " + one.word);
            one.radio = line.radio;
            one.tones = "feedLine who" + std::to_string(line.whoTone) + " whom" + std::to_string(line.whomTone) + (line.radio ? " radio" : "");
            now.push_back(one);
        }
    if (now.size() == m_feed.size() && std::equal(now.begin(), now.end(), m_feed.begin(), [](const ShownFeed& a, const ShownFeed& b) {
            return a.who == b.who && a.whom == b.whom && a.icon == b.icon && a.word == b.word && a.tones == b.tones;
        }))
        return;
    m_feed.swap(now);
    m_model.DirtyVariable("cardFeed");
}

void Card::people(const std::vector<CardPerson>& all)
{
    // Where the enemy blinds him there is nobody but he himself: nothing below the snow that a click could find, either.
    std::vector<CardPerson> himself;
    for (const CardPerson& one : all)
        if (m_jammed && one.kind == CardPerson::Himself)
            himself.push_back(one);
    const std::vector<CardPerson>& people = m_jammed ? himself : all;
    const bool live = std::any_of(people.begin(), people.end(), [](const CardPerson& one) { return one.kind >= CardPerson::Ally; });
    if (live != m_live)
    {
        m_live = live;
        if (m_card)
            fill(*m_card);
        m_model.DirtyVariable("cardLive");
        if (m_card)
            fill(*m_card);
    }
    m_persons.clear();
    std::vector<ShownPerson> now;
    std::vector<Glide> places;
    if (m_card && m_card->metres > 0.0)
        for (const CardPerson* const there : inPlace(people))
        {
            const CardPerson& person = *there;
            m_persons.push_back(person);
            ShownPerson one;
            one.icon = image(person.icon, "contain");
            one.picked = !m_who.empty() && person.id == m_who;
            one.label = person.label;
            one.kind = person.leader && person.squad && (person.kind == CardPerson::Ally || person.kind == CardPerson::Own) ? CardPerson::Troop : person.kind;
            if (one.kind != person.kind)
                one.label = std::to_string(person.squad);
            if (person.chief)                   // one white dot among all the others was hardly seen
            {
                one.kind = CardPerson::Mate;
                one.label.clear();
                one.icon = image("images/chief.png", "contain");
                one.chief = true;
            }
            one.told = person.word.empty() && person.kind == CardPerson::Ride && person.leader && person.squad ? std::to_string(person.squad) : person.word;
            one.lit = person.lit;
            one.role = person.lit && person.kind == CardPerson::Empty;          // he is to press on one of them
            one.beyond = (m_card->across(person.x) - m_x) * m_zoom / m_wide > 0.84;
            one.turns = person.turns;
            one.tone = person.tone;
            one.colour = !person.colour.empty() ? Rml::String(person.colour) : Rml::String(colourOf(person.kind));
            if (person.kind == CardPerson::Duty)
            {
                one.icon = person.icon.empty() ? Rml::String("none") : Rml::String("image( \"" + person.icon + "\" contain left center )");
                one.aside = std::to_string(person.beside * 40 - 19) + "dp";
            }
            if (person.turns && !person.chief && person.icon.empty() && (person.kind == CardPerson::Ally || person.kind == CardPerson::Own || person.kind == CardPerson::Enemy))
                one.icon = image("images/man.png", "contain");
            const bool vehicle = person.kind == CardPerson::Ride || person.kind == CardPerson::Empty;
            if (m_chief && !m_only.empty() && (vehicle || person.kind == CardPerson::Ally || person.kind == CardPerson::Own || person.kind == CardPerson::Troop || person.kind == CardPerson::TroopChosen))
            {
                one.role = seeks(person);
                one.pale = !one.role;
                if (one.role && !vehicle)           // the picture of his class, and beside it the squad that he leads
                {
                    if (one.kind == CardPerson::Troop || one.kind == CardPerson::TroopChosen)
                        one.told = one.label;
                    one.kind = CardPerson::Ally;
                    one.label.clear();
                    one.chief = false;
                    one.icon = image(person.role, "contain");
                }
            }
            one.dress();
            now.push_back(one);
            Glide place;
            place.key = keyOf(person);
            place.to[0] = m_card->across(person.x);
            place.to[1] = m_card->down(person.z);
            place.to[3] = person.turn;
            place.player = person.player;
            place.thing = person.thing;
            place.contact = person.contact;
            place.alpha = person.alpha;
            place.turns = person.turns;
            places.push_back(place);
        }
    glides(m_glides, places);
    m_everyone.swap(now);
    showPeople();
    put(m_tagging, !m_tagKey.empty() && std::any_of(m_glides.begin(), m_glides.end(), [this](const Glide& one) { return one.key == m_tagKey; }), "cardTagging");
    nears();
    feeds();
    if (!m_who.empty())
        tellPerson();
}

static bool alike(const ShownPerson& one, const ShownPerson& other)
{
    return one.classes == other.classes && one.label == other.label && one.kind == other.kind && one.icon == other.icon && one.turns == other.turns && one.colour == other.colour
        && one.aside == other.aside && one.told == other.told;
}

void Card::showPeople()
{
    const std::size_t count = std::min(m_everyone.size(), m_most), before = m_people.size();
    bool changed = count != before;
    m_people.resize(count);
    for (std::size_t i = 0; i < count; ++i)     // where they are is no reason to write the page anew: moveAll() sees to that
        if (i >= before || !alike(m_people[i], m_everyone[i]))
        {
            m_people[i] = m_everyone[i];
            m_model.DirtyElement("cardPeople", static_cast<int>(i));     // also one beyond the end: the page may still have a mark for it from before the list got shorter
            changed = true;
        }
    if (count != before)
        m_model.DirtyElement("cardPeople", static_cast<int>(std::max(count, before)));
    if (changed)
        moveAll();                              // a mark of the page may stand for another one from now on
}

static const double kJustLoaded = 0.5;       // seconds

void Card::begins()
{
    m_most = 0;
    m_people.clear();
}

// A long way at one stroke is another place, and no way.
void Card::aim(Glide& one, const double* to) const
{
    // Of whom is looked at with every picture one step can be long after a long rest, into a vehicle: that is no slow way.
    one.heads(to, m_clock, 0.03 + (m_card && m_card->metres > 0.0 ? 60.0 / m_card->metres : 0.0), one.live ? 0.1 : 1.5);
}

// `now` has where each of them is going to be.
void Card::glides(std::vector<Glide>& all, std::vector<Glide>& now) const
{
    std::map<std::string, const Glide*> before;
    for (const Glide& one : all)
        before[one.key] = &one;
    for (std::size_t i = 0; i < now.size(); ++i)
    {
        Glide& one = now[i];
        const auto known = before.find(one.key);
        // The mark of the page belongs to the place in the list, and not to who is there.
        const void* const element = i < all.size() ? all[i].element : nullptr;
        double told[3] = { 0.0, 0.0, 0.0 };
        if (i < all.size())
            std::copy(all[i].told, all[i].told + 3, told);
        if (known == before.end())
        {
            std::copy(one.to, one.to + 4, one.now);
            std::copy(one.to, one.to + 4, one.from);
            one.at = one.drawn = m_clock;
        }
        else
        {
            const Glide wanted = one;
            one = *known->second;
            one.player = wanted.player;
            one.thing = wanted.thing;
            one.contact = wanted.contact;
            one.zone = wanted.zone;
            one.flies = wanted.flies;
            one.turns = wanted.turns;
            if (!one.live)                      // else it is known better than from the last look
            {
                aim(one, wanted.to);
                one.alpha = wanted.alpha;
            }
        }
        one.element = element;
        one.alphaTold = i < all.size() ? all[i].alphaTold : -1.0;
        one.grownTold = i < all.size() ? all[i].grownTold : 1.0;
        std::copy(told, told + 3, one.told);
    }
    all.swap(now);
}

// Where those are now who are looked at with every picture. They go as smoothly as in the match itself.
void Card::follow()
{
    m_stands.clear();
    m_followed.clear();
    for (std::vector<Glide>* const all : { &m_glides, &m_placeGlides, &m_ringGlides })
        for (Glide& one : *all)
            if (one.player != CardStand::kNobody || one.thing || one.contact || one.flies)
            {
                CardStand stand;
                stand.contact = one.contact;
                stand.zone = one.flies;
                stand.alpha = one.alpha;
                stand.player = one.player;
                stand.thing = one.thing;
                m_stands.push_back(stand);
                m_followed.push_back(&one);
            }
    if (m_stands.empty() || !m_card || m_card->metres <= 0.0)
        return;
    m_game.whereNow(m_stands);
    for (std::size_t i = 0; i < m_stands.size(); ++i)
    {
        const CardStand& stand = m_stands[i];
        Glide& one = *m_followed[i];
        const bool known = one.live;
        one.live = stand.there;
        if (!one.live)
            continue;
        one.alpha = stand.alpha;
        const double to[4] = { m_card->across(stand.x), m_card->down(stand.z), one.to[2], stand.zone ? one.to[3] : stand.turn };
        // What the drone has found goes softly by itself, and is somewhere else when it comes again. Whoever has just come upon the map is there at once, too: the list that he
        // is from can be older than this picture.
        if (one.contact || !known)
        {
            for (double* const all : { one.now, one.from, one.to })
                std::copy(to, to + 4, all);
            one.at = one.drawn = m_clock;
        }
        else
            aim(one, to);
    }
}

// The mark stays at the corner of the ground, and is only drawn somewhere else: by parts of a pixel, and nothing is laid out for that. Where it rests it
// stands on whole ones, for what is written there is to be read. `noses`: what points ahead is a thing of its own, and the rest stays upright.
void Card::stand(Rml::Element& one, Glide& place, double left, double top, bool noses, double grows) const
{
    const double size = m_pixels * m_zoom;
    double to[3] = { left * size, top * size, place.turns ? place.now[3] : 0.0 };
    if (standsStill() && std::equal(place.now, place.now + 2, place.to))
        to[0] = std::floor(to[0] + 0.5), to[1] = std::floor(to[1] + 0.5);
    const bool fresh = place.element != &one || !one.GetLocalProperty(Rml::PropertyId::Transform);
    if (std::fabs(place.alpha - place.alphaTold) > 0.02 && (place.alpha < 1.0 || place.alphaTold >= 0.0))
    {
        one.SetProperty(Rml::PropertyId::Opacity, Rml::Property(static_cast<float>(place.alpha), Rml::Unit::NUMBER));
        place.alphaTold = place.alpha;
    }
    if (!fresh && std::fabs(to[0] - place.told[0]) < 0.02 && std::fabs(to[1] - place.told[1]) < 0.02 && std::fabs(to[2] - place.told[2]) < 0.2 && std::fabs(grows - place.grownTold) < 0.0005)
        return;
    Rml::Transform::PrimitiveList list;
    list.push_back(Rml::Transforms::Translate2D(static_cast<float>(to[0]), static_cast<float>(to[1])));
    if (place.turns && !noses)
        list.push_back(Rml::Transforms::Rotate2D(static_cast<float>(to[2])));
    if (std::fabs(grows - 1.0) >= 0.0005)
        list.push_back(Rml::Transforms::Scale2D(static_cast<float>(grows)));
    place.grownTold = grows;
    one.SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(list)));
    if (noses && place.turns)
        for (int i = 0; i < one.GetNumChildren(); ++i)
            if (one.GetChild(i)->GetTagName() == "nose")
            {
                Rml::Transform::PrimitiveList round;
                round.push_back(Rml::Transforms::Rotate2D(static_cast<float>(to[2])));
                one.GetChild(i)->SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(round)));
            }
    if (fresh)                                  // until now it was where nobody is
        one.SetProperty(Rml::PropertyId::Visibility, Rml::Property(Rml::Style::Visibility::Visible));
    place.element = &one;
    std::copy(to, to + 3, place.told);
}

// The ground goes along below the hand, and on by itself, by parts of a pixel as well.
void Card::shift()
{
    Rml::Element* const plan = element("cardMap");
    Rml::Element* const sheet = plan ? plan->GetFirstChild() : nullptr;
    if (!sheet || m_pixels <= 0.0)
        return;
    double to[2] = { -m_x * m_zoom * m_pixels, -m_y * m_zoom * m_pixels };
    if (standsStill() || m_held)
        to[0] = std::floor(to[0] + 0.5), to[1] = std::floor(to[1] + 0.5);
    if (m_sheet == sheet && sheet->GetLocalProperty(Rml::PropertyId::Transform) && std::fabs(to[0] - m_sheetAt[0]) < 0.02 && std::fabs(to[1] - m_sheetAt[1]) < 0.02)
        return;
    Rml::Transform::PrimitiveList list;
    list.push_back(Rml::Transforms::Translate2D(static_cast<float>(to[0]), static_cast<float>(to[1])));
    sheet->SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(list)));
    m_sheet = sheet;
    std::copy(to, to + 2, m_sheetAt);
}

// Where the enemy blinds him nothing is left of the map but he himself.
void Card::standInSnow()
{
    Rml::Element* const mark = m_snows ? element("cardSelf") : nullptr;
    const double size = m_pixels * m_zoom;
    if (!mark || size <= 0.0)
        return;
    for (std::size_t i = 0; i < m_glides.size() && i < m_people.size(); ++i)
        if (m_people[i].kind == CardPerson::Himself)
        {
            Glide place = m_glides[i];
            place.element = m_self.element;
            place.alpha = place.alphaTold = 1.0;
            place.grownTold = m_self.grownTold;
            std::copy(m_self.told, m_self.told + 3, place.told);
            stand(*mark, place, place.now[0] + (m_sheetAt[0] + place.aside[0]) / size, place.now[1] + (m_sheetAt[1] + place.aside[1]) / size, true);
            m_self = place;
            return;
        }
}

// With every picture.
void Card::moveAll()
{
    const auto step = [this](std::vector<Glide>& all) {
        for (Glide& one : all)
            one.goes(m_clock);
    };
    step(m_glides);
    step(m_ringGlides);
    step(m_placeGlides);
    sweepNow();
    Rml::Element* const plan = element("cardMap");
    Rml::Element* const sheet = plan ? plan->GetFirstChild() : nullptr;
    if (!sheet || m_pixels <= 0.0 || (m_glides.empty() && m_ringGlides.empty() && m_placeGlides.empty()))
        return;
    if (m_snapped)
        for (const Glide& one : m_glides)
            if (one.key == m_snap)
            {
                aimAt(one.now[0], one.now[1]);
                break;
            }
    if (m_aims > 0.0 && m_pointed && !m_snapped && !m_aimFixed)         // the map goes on below a pointer that stands still
    {
        const double across = m_x + m_pointAt[0] * m_wide / m_zoom, down = m_y + m_pointAt[1] * m_high / m_zoom;
        if (std::fabs(across - m_aimAt[0]) + std::fabs(down - m_aimAt[1]) > 1.0e-6)
            aimAt(across, down);
        put(m_aiming, true, "cardAiming");      // also for a pointer that was there before he took it into his hand
    }
    measureWords(*sheet);
    makeWay(*sheet);
    const double size = m_pixels * m_zoom;
    std::size_t person = 0, ring = 0, way = 0, spot = 0;
    for (int i = 0; i < sheet->GetNumChildren(); ++i)
    {
        Rml::Element* const one = sheet->GetChild(i);
        if (one->HasAttribute("data-for"))
            continue;                           // what a list of the page is made from
        if (person < m_glides.size() && person < m_people.size() && one->IsClassSet("cardPerson"))
        {
            Glide& place = m_glides[person];
            const bool upright = m_people[person].role && m_people[person].kind == CardPerson::Ally;            // the picture of a class: only what points goes round it
            const int kind = upright ? static_cast<int>(CardPerson::Mate) : m_people[person].kind;
            ++person;
            stand(*one, place, place.now[0] + place.aside[0] / size, place.now[1] + place.aside[1] / size,
                  kind != CardPerson::Ally && kind != CardPerson::Own && kind != CardPerson::Ride && kind != CardPerson::Enemy && kind != CardPerson::EnemyRide && kind != CardPerson::Empty && kind != CardPerson::Landmark);
        }
        else if (one->IsClassSet("cardNear") && m_rounds)
        {
            Rml::Transform::PrimitiveList list;
            list.push_back(Rml::Transforms::Translate2D(static_cast<float>(m_roundAt[0] * size), static_cast<float>(m_roundAt[1] * size)));
            one->SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(list)));
            one->SetProperty(Rml::PropertyId::Visibility, Rml::Property(Rml::Style::Visibility::Visible));
        }
        else if (one->IsClassSet("cardTagged"))
        {
            for (const Glide& place : m_glides)
                if (place.key == m_tagKey)
                {
                    Rml::Transform::PrimitiveList list;
                    list.push_back(Rml::Transforms::Translate2D(static_cast<float>(place.now[0] * size + place.aside[0]), static_cast<float>(place.now[1] * size + place.aside[1])));
                    one->SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(list)));
                    one->SetProperty(Rml::PropertyId::Visibility, Rml::Property(Rml::Style::Visibility::Visible));
                    break;
                }
        }
        else if (one->IsClassSet("cardNear"))   // the ring goes along with the mark that it is about
        {
            for (const Glide& place : m_glides)
                if (place.key == m_nearKey)
                {
                    Rml::Transform::PrimitiveList list;
                    list.push_back(Rml::Transforms::Translate2D(static_cast<float>(place.now[0] * size + place.aside[0]), static_cast<float>(place.now[1] * size + place.aside[1])));
                    one->SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(list)));
                    one->SetProperty(Rml::PropertyId::Visibility, Rml::Property(Rml::Style::Visibility::Visible));
                    break;
                }
        }
        else if (spot < m_placeGlides.size() && one->IsClassSet("cardPlace"))
        {
            Glide& place = m_placeGlides[spot++];
            stand(*one, place, place.now[0], place.now[1], true);
        }
        else if (ring < m_ringGlides.size() && one->IsClassSet("cardAir"))
        {
            Glide& place = m_ringGlides[ring++];
            // The box is as wide as the circle is going to be. One that the enemy closes in on got smaller with every news of the server, by 30 metres at a time.
            stand(*one, place, place.now[0] - place.to[2], place.now[1] - place.to[2], true, place.to[2] > 0.0 ? place.now[2] / place.to[2] : 1.0);
            if (ring <= m_rings.size() && !m_rings[ring - 1].uv.empty() && m_card->zoom > 0.0)          // the ground that is seen torn in it
            {
                char text[80];
                std::snprintf(text, sizeof text, "%.5f %.5f %.5f", (place.now[0] - place.now[2] - m_card->left) / m_card->zoom, (place.now[1] - place.now[2] - m_card->top) / m_card->zoom,
                              2.0 * place.now[2] / m_card->zoom);
                for (int k = 0; k < one->GetNumChildren(); ++k)
                    if (one->GetChild(k)->GetTagName() == "jam" && one->GetChild(k)->GetAttribute<Rml::String>("uv", "") != text)
                        one->GetChild(k)->SetAttribute("uv", Rml::String(text));
            }
            if (place.zone)
                drawBeam(*one, place);
        }
        else if (way < m_lines.size() && one->IsClassSet("cardWay"))
        {
            const CardWay& line = m_lines[way++];
            if (line.from.empty() || line.path.size() < 2)
                continue;
            for (const Glide& place : m_glides)
                if (place.key == line.from)
                {
                    char text[96];
                    std::snprintf(text, sizeof text, "%.4f %.4f %.4f %.4f", place.now[0] + place.aside[0] / size, place.now[1] + place.aside[1] / size,
                                  m_card->across(line.path.back().first), m_card->down(line.path.back().second));
                    for (int k = 0; k < one->GetNumChildren(); ++k)
                        if (one->GetChild(k)->GetTagName() == "way" && one->GetChild(k)->GetAttribute<Rml::String>("path", "") != text)
                            one->GetChild(k)->SetAttribute("path", Rml::String(text));
                    break;
                }
        }
    }
    labels(*sheet);
}

// Where the beam points by which those are found whom the map shows: it is drawn as it goes, and not by a clock of the page. The picture has its bright edge at the
// top and what it leaves behind on the left; the beam goes against the clock, so that is on its right.
// That of a cone swings between its edges, and the wave of a pulse goes from the middle to the edge and is gone until the next one.
void Card::drawBeam(Rml::Element& ring, Glide& place)
{
    double at = 0.0, way = 0.0, rest = 0.0;
    const bool swings = m_game.swingAt(place.zone, at), pulses = !swings && m_game.pulseAt(place.zone, way, rest);
    if (swings)
        at += place.now[3];                     // the cone may be on its way to where the match has it
    else if (!pulses && !m_game.beamAt(place.zone, at))
    {
        if (place.beamed)                       // it is over: while the circle fades its beam stays where it was, but a wave would not fade with it, for its opacity is its own
        {
            for (int i = 0; i < ring.GetNumChildren(); ++i)
                if (ring.GetChild(i)->IsClassSet("airPulse") && ring.GetChild(i)->GetLocalProperty(Rml::PropertyId::Opacity))
                    ring.GetChild(i)->RemoveProperty(Rml::PropertyId::Opacity);
            return;
        }
        at = 180.0 - 360.0 * (m_clock / 1.5708 - std::floor(m_clock / 1.5708));
    }
    else
        place.beamed = true;
    place.beamed = place.beamed || swings;
    for (int i = 0; i < ring.GetNumChildren(); ++i)
    {
        Rml::Element& one = *ring.GetChild(i);
        Rml::Transform::PrimitiveList list;
        if (one.IsClassSet("airBeam") && !pulses)
        {
            list.push_back(Rml::Transforms::Rotate2D(static_cast<float>(at)));
            list.push_back(Rml::Transforms::Scale2D(-1.0f, 1.0f));
        }
        else if (one.IsClassSet("airPulse") && pulses)
        {
            const float wide = static_cast<float>(std::max(0.02, way));
            list.push_back(Rml::Transforms::Scale2D(wide, wide));
            one.SetProperty(Rml::PropertyId::Opacity, Rml::Property(static_cast<float>(way < 1.0 ? 0.95 - 0.35 * way : std::max(0.0, 0.6 - 3.0 * rest)), Rml::Unit::NUMBER));
        }
        else
            continue;
        one.SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(list)));
    }
}

// How much of the way a mark goes that slides aside: most of it in a tenth of a second.
static double slides(double& last, double now)
{
    const double seconds = std::max(0.0, now - last);
    last = now;
    return 1.0 - std::exp(-seconds / 0.09);
}

void Card::measureWords(Rml::Element& sheet)
{
    const double size = m_pixels * m_zoom;
    m_words.clear();
    for (std::size_t i = 0; m_card && m_named && i < m_nameBoxes.size() && i < m_card->flags.size(); ++i)
        if (m_nameBoxes[i].wide > 0.0)
        {
            m_words.push_back(m_nameBoxes[i]);
            m_words.back().x += m_card->flags[i].x * size;
            m_words.back().y += m_card->flags[i].y * size;
        }
    std::size_t person = 0;
    if (std::none_of(m_people.begin(), m_people.end(), [](const ShownPerson& one) { return one.kind == CardPerson::Duty; }))
        return;
    for (int i = 0; i < sheet.GetNumChildren() && person < std::min(m_glides.size(), m_people.size()); ++i)
    {
        Rml::Element* const one = sheet.GetChild(i);
        if (one->HasAttribute("data-for") || !one->IsClassSet("cardPerson"))
            continue;
        const Glide& place = m_glides[person];
        if (m_people[person++].kind != CardPerson::Duty)
            continue;
        for (int k = 0; k < one->GetNumChildren(); ++k)
            if (one->GetChild(k)->IsClassSet("personMark"))
            {
                MapLabel box;
                box.x = place.now[0] * size + one->GetOffsetLeft() + one->GetChild(k)->GetOffsetLeft();
                box.y = place.now[1] * size + one->GetOffsetTop() + one->GetChild(k)->GetOffsetTop();
                box.wide = one->GetChild(k)->GetOffsetWidth();
                box.high = one->GetChild(k)->GetOffsetHeight();
                m_words.push_back(box);
            }
    }
}

void Card::makeWay(Rml::Element& sheet)
{
    const double size = m_pixels * m_zoom;
    const auto numbered = [](int kind) {
        return kind == CardPerson::Mate || kind == CardPerson::Hurt || kind == CardPerson::Chosen || kind == CardPerson::Troop || kind == CardPerson::TroopChosen;
    };
    const std::size_t count = std::min(m_people.size(), m_glides.size());
    if (!m_card || std::none_of(m_people.begin(), m_people.end(), [&](const ShownPerson& one) { return numbered(one.kind); }))
        return;
    struct Numbered { int number; Glide* place; MapDisc disc; };
    std::vector<Numbered> all;
    std::vector<MapDisc> fixed;
    std::size_t person = 0;
    for (int i = 0; i < sheet.GetNumChildren() && person < count; ++i)
    {
        Rml::Element* const one = sheet.GetChild(i);
        if (one->HasAttribute("data-for") || !one->IsClassSet("cardPerson"))
            continue;
        const ShownPerson& shown = m_people[person];
        Glide& place = m_glides[person++];
        if (!numbered(shown.kind) && shown.kind != CardPerson::Himself)
        {
            place.aside[0] = place.aside[1] = 0.0;
            continue;
        }
        MapDisc disc;
        for (int k = 0; k < one->GetNumChildren(); ++k)
            if (one->GetChild(k)->IsClassSet("personBadge") || one->GetChild(k)->IsClassSet("personMark"))
                disc.size = std::max(disc.size, static_cast<double>(one->GetChild(k)->GetOffsetWidth()));
        disc.x = place.now[0] * size;
        disc.y = place.now[1] * size;
        if (shown.kind == CardPerson::Himself)
            fixed.push_back(disc);
        else
            all.push_back({ std::atoi(shown.label.c_str()), &place, disc });
    }
    const double pole = 2.0 * contents().number("map.flagSize") * m_context.GetDensityIndependentPixelRatio();
    double aside = 0.0, above = 0.0;
    flagMiddle(aside, above);
    for (const CardFlag& flag : m_card->flags)
    {
        MapDisc disc;
        disc.x = flag.x * size + aside;
        disc.y = flag.y * size - above;
        disc.size = pole;
        fixed.push_back(disc);
    }
    std::stable_sort(all.begin(), all.end(), [](const Numbered& one, const Numbered& other) { return one.number < other.number; });
    std::vector<MapDisc> discs;
    for (const Numbered& one : all)
        discs.push_back(one.disc);
    std::vector<MapAside> asides(all.size());
    for (std::size_t i = 0; i < all.size(); ++i)
        asides[i].x = all[i].place->aside[0], asides[i].y = all[i].place->aside[1];
    keepRoom(discs, asides, m_clock - m_wayAt, fixed, m_words);
    m_wayAt = m_clock;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        all[i].place->aside[0] = std::fabs(asides[i].x) < 0.05 ? 0.0 : asides[i].x;
        all[i].place->aside[1] = std::fabs(asides[i].y) < 0.05 ? 0.0 : asides[i].y;
    }
}

void Card::shownAt(const std::string& key, double& x, double& z) const
{
    const double size = m_pixels * m_zoom;
    if (!m_card || size <= 0.0)
        return;
    for (const Glide& one : m_glides)
        if (one.key == key)
        {
            x = m_card->eastOf(one.now[0] + one.aside[0] / size);
            z = m_card->northOf(one.now[1] + one.aside[1] / size);
        }
}

// Over the map of a commander there is a row of buttons.
double Card::tools() const { return m_chief ? 44.0 * m_context.GetDensityIndependentPixelRatio() : 0.0; }

void Card::labels(Rml::Element& sheet)
{
    if (m_ringGlides.empty())
        return;
    const double size = m_pixels * m_zoom, wide = m_wide * m_pixels, high = m_high * m_pixels, top = tools(), part = slides(m_labelsAt, m_clock);
    std::vector<MapLabel> all, fixed;
    std::vector<std::pair<std::size_t, Rml::Element*>> whose;
    const double pole = contents().number("map.flagSize") * m_context.GetDensityIndependentPixelRatio();
    double aside = 0.0, above = 0.0;
    flagMiddle(aside, above);
    for (std::size_t i = 0; m_card && i < m_card->flags.size(); ++i)
    {
        const double x = m_card->flags[i].x * size + m_sheetAt[0] + aside, y = m_card->flags[i].y * size + m_sheetAt[1] - above;
        MapLabel box;
        box.x = x - pole;
        box.y = y - pole;
        box.wide = box.high = 2.0 * pole;
        fixed.push_back(box);
    }
    for (MapLabel box : m_words)
    {
        box.x += m_sheetAt[0];
        box.y += m_sheetAt[1];
        fixed.push_back(box);
    }
    std::size_t ring = 0;
    for (int i = 0; i < sheet.GetNumChildren() && ring < m_ringGlides.size(); ++i)
    {
        Rml::Element* const one = sheet.GetChild(i);
        if (one->HasAttribute("data-for") || !one->IsClassSet("cardAir"))
            continue;
        const Glide& place = m_ringGlides[ring];
        const double room = place.now[2] * size / m_context.GetDensityIndependentPixelRatio();         // for the words in it: smaller ones, the time alone, nothing
        one->SetClass("tight", room < 86.0);
        one->SetClass("tiny", room < 52.0);
        one->SetClass("none", room < 20.0);
        for (int k = 0; k < one->GetNumChildren(); ++k)
        {
            Rml::Element* const told = one->GetChild(k);
            Rml::Element* const pill = told->IsClassSet("cardAirTold") && told->IsVisible() ? told->GetFirstChild() : nullptr;
            if (!pill)
                continue;
            MapLabel label;
            label.wide = pill->GetOffsetWidth();
            label.high = pill->GetOffsetHeight();
            label.x = place.told[0] + m_sheetAt[0] + told->GetOffsetLeft() + 0.5 * (told->GetOffsetWidth() - label.wide);
            label.y = place.told[1] + m_sheetAt[1] + told->GetOffsetTop();
            const double x = place.now[0] * size + m_sheetAt[0], y = place.now[1] * size + m_sheetAt[1], reach = place.now[2] * size;
            label.seen = x + reach > 0.0 && x - reach < wide && y + reach > 0.0 && y - reach < high && !(ring < m_rings.size() && m_rings[ring].gone);
            all.push_back(label);
            whose.push_back({ ring, told });
        }
        ++ring;
    }
    std::vector<MapLabel> settled = all;
    settle(settled, wide, high, top, fixed);
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const bool hides = !all[i].seen && !(whose[i].first < m_rings.size() && m_rings[whose[i].first].gone);
        if (hides)
            settled[i].x = wide + 20.0;         // it goes out of sight with its zone, and leaves no piece of itself at the edge
        if (all[i].wide <= 0.0)
            continue;
        Glide& place = m_ringGlides[whose[i].first];
        const bool fresh = place.label != whose[i].second;
        const double to[2] = { settled[i].x - all[i].x, settled[i].y - all[i].y };
        int aside[2];
        for (int axis = 0; axis < 2; ++axis)
        {
            const double left = to[axis] - place.aside[axis];
            place.aside[axis] = fresh || hides || place.hides || std::fabs(left) < 0.5 ? to[axis] : place.aside[axis] + left * part;
            aside[axis] = static_cast<int>(std::floor(place.aside[axis] + 0.5));
        }
        place.hides = hides;
        if (!fresh && aside[0] == place.asideTold[0] && aside[1] == place.asideTold[1])
            continue;
        Rml::Transform::PrimitiveList list;
        list.push_back(Rml::Transforms::Translate2D(static_cast<float>(aside[0]), static_cast<float>(aside[1])));
        whose[i].second->SetProperty(Rml::PropertyId::Transform, Rml::Transform::MakeProperty(std::move(list)));
        place.label = whose[i].second;
        std::copy(aside, aside + 2, place.asideTold);
    }
}

void Card::placing(bool on)
{
    if (on == m_placing)
        return;
    m_placing = on;
    m_model.DirtyVariable("cardPlacing");
}

bool Card::seeks(const CardPerson& person) const
{
    return m_chief && !m_only.empty() && (m_only.count(person.role) || std::any_of(person.aboard.begin(), person.aboard.end(), [this](const std::string& role) { return m_only.count(role) != 0; }));
}

void Card::roles(const std::vector<CardRole>& all)
{
    m_roles = all;
    if (all.empty())
        m_only.clear();
    tellRoles();
}

void Card::tellRoles()
{
    std::vector<ShownRole> now[2];
    std::string told;
    for (const CardRole& role : m_roles)
    {
        ShownRole one;
        one.icon = image(role.icon, "contain");
        one.count = std::to_string(role.count);
        one.on = m_only.count(role.id) != 0;
        now[role.ride ? 1 : 0].push_back(one);
        if (one.on)
            told += (told.empty() ? "" : ", ") + role.name;
    }
    put(m_onlyTold, Rml::String(told), "cardOnly");
    const auto same = [](const ShownRole& a, const ShownRole& b) { return a.icon == b.icon && a.count == b.count && a.on == b.on; };
    std::vector<ShownRole>* const shown[] = { &m_classes, &m_rides };
    static const char* const kNames[] = { "cardClasses", "cardRides" };
    for (int i = 0; i < 2; ++i)
        if (now[i].size() != shown[i]->size() || !std::equal(now[i].begin(), now[i].end(), shown[i]->begin(), same))
        {
            shown[i]->swap(now[i]);
            m_model.DirtyVariable(kNames[i]);
        }
}

void Card::endsAbove(const char* part)
{
    Rml::Element* const list = element("cardList");
    Rml::Element* const below = m_full ? element(part) : nullptr;
    const float high = below && below->IsVisible() ? below->GetBox().GetSize(Rml::BoxArea::Border).y : 0.0f;
    if (!list || high == m_endsAbove)
        return;
    m_endsAbove = high;
    if (high > 0.0f)                            // 24 dp are below that part, 14 between the two
        list->SetProperty(Rml::PropertyId::Bottom, Rml::Property(high + 38.0f * m_context.GetDensityIndependentPixelRatio(), Rml::Unit::PX));
    else
        list->RemoveProperty(Rml::PropertyId::Bottom);
}

void Card::loaded()
{
    m_endsAbove = -1.0f;
    m_fresh = true;
    m_loadedAt = m_clock;
    m_hidden.clear();
    // What the last page showed of a jammer is of then: this one is told anew, and what ended in between is not seen to end now.
    m_jammed = m_snows = false;
    m_model.DirtyVariable("cardJammed");
    m_model.DirtyVariable("cardSnows");
}

void Card::jammed(bool on)
{
    if (on == m_jammed)
        return;
    m_jammed = on;
    if (on)
        put(m_snowAtOnce, m_clock - m_loadedAt < kJustLoaded, "cardSnowAtOnce");
    m_clearFor = 0.0;
    m_snows = on || m_clock - m_loadedAt >= kJustLoaded;
    m_model.DirtyVariable("cardJammed");
    m_model.DirtyVariable("cardSnows");
}

void Card::aims(double metres, bool cone, Band band)
{
    put(m_aimCone, cone, "aimCone");
    if (metres == m_aims && band == m_strip)
        return;
    m_strip = band;
    put(m_banded, band != NoBand, "aimBand");
    m_aims = metres;
    aimAt(m_aimAt[0], m_aimAt[1]);              // wider or narrower about where it is
    if (metres <= 0.0)
    {
        put(m_aiming, false, "cardAiming");
        m_aimFixed = false;
    }
}

double Card::metresOf(double size) const
{
    Window seen;
    return window(seen) ? size * m_context.GetDensityIndependentPixelRatio() * seen.metres : size;
}

void Card::rings(const std::vector<CardRing>& rings)
{
    std::vector<ShownRing> now;
    std::vector<Glide> places;
    std::vector<double> gone;
    if (m_card && m_card->metres > 0.0)
        for (const CardRing& ring : rings)
        {
            ShownRing one;
            one.label = ring.label;
            one.tone = ring.tone;
            one.limit = ring.tone == "limit";
            one.jam = ring.tone == "jam";
            one.shield = one.jam && ring.what == "shield";      // each thing that it does has a colour of its own
            one.decoys = one.jam && ring.what == "decoys";
            one.foe = ring.tone == "foe";
            one.drone = ring.tone == "drone";
            one.radar = ring.tone == "radar";
            one.swept = one.radar && ring.zone;
            one.fire = ring.tone == "fire";
            one.land = ring.tone == "land";
            one.goal = ring.tone == "goal";
            one.asked = ring.tone == "asked";
            one.here = ring.tone == "here";
            one.ship = ring.tone == "ship";
            one.spot = ring.tone == "spot";
            one.impact = ring.tone == "impact";
            one.cone = one.drone && ring.what == "cone";
            one.pulse = one.drone && ring.what == "pulse";
            one.steady = one.drone && ring.what == "steady";
            if (!one.limit && !one.radar && !one.goal && !one.asked && !one.here && !one.spot && !one.impact)
                one.icon = image(std::string("images/order_") + (one.foe ? "jam" : one.fire ? "artillery" : ring.tone) + ".png", "contain");
            if (one.asked && !ring.what.empty())
                one.icon = image("images/order_" + ring.what + ".png", "contain");
            one.tint = one.radar ? "#5dffb080" : "#5dffb0";
            if (one.jam || one.foe || one.drone)
            {
                // How it looks is the mod's to say, in the file of that asset: docs/command-assets.md, "How it looks". Else the pages have something for each. Where the enemy blinds
                // him there is a hole, whatever it looks like; what his own side jams hides nothing from him, and what keeps missiles away hides nothing from anybody.
                static const char* const kHide[] = { "lost", "snow", "glitch", "dead" };
                one.hole = one.foe && (ring.what == "blind" || ring.what == "both");
                if (one.hole && m_clock - m_loadedAt < kJustLoaded)
                    m_hidden.insert(ring.key);
                one.atonce = one.hole && m_hidden.count(ring.key) != 0;
                std::string look = !ring.look.empty() ? ring.look : one.foe ? contents().word("map.jammer.enemy") : one.jam ? contents().word("map.jammer.own") : contents().word("map.drone");
                if (one.hole && look == "snow")         // what the files of before 29 December 2026 say of it
                    look = "lost";
                if (!one.hole && !one.drone && std::any_of(std::begin(kHide), std::end(kHide), [&look](const char* word) { return look == word; }))
                    look = "beam";
                // A drone that looks one way is its cone, whatever its circle would look like: there is none about it.
                one.look = look == "rings" || one.cone || (one.drone && look == "beam" && ring.colour.empty()) ? std::string() : look;
                one.tint = !ring.colour.empty() ? ring.colour
                         : one.foe ? contents().word("map.jammer.enemy.colour") : one.shield ? contents().word("map.jammer.own.shield.colour") : one.decoys ? contents().word("map.jammer.own.decoys.colour")
                         : one.jam ? contents().word("map.jammer.own.colour") : contents().word("map.drone.colour");
                one.frames = ring.frames;
                one.rate = ring.rate;
                double& most = m_jams[ring.tone + ring.key];
                most = std::max(most, static_cast<double>(ring.seconds));
                if ((one.jam || one.foe || (one.drone && look != "beam")) && most > 0.0)
                    one.share = ring.seconds / most;
                char text[80];
                std::snprintf(text, sizeof text, "%d:%02d", ring.seconds / 60, ring.seconds % 60);
                one.sign = one.hole && ring.seconds > 0 ? text : "";
                if (look == "glitch" && m_card->zoom > 0.0)
                {
                    const double half = ring.metres / m_card->metres;
                    std::snprintf(text, sizeof text, "%.5f %.5f %.5f", (m_card->across(ring.x) - half - m_card->left) / m_card->zoom, (m_card->down(ring.z) - half - m_card->top) / m_card->zoom, 2.0 * half / m_card->zoom);
                    one.uv = text;
                    one.ground = m_card->ground;
                }
            }
            now.push_back(one);
            Glide place;
            place.key = ring.tone + "/" + (ring.key.empty() ? std::to_string(now.size()) : ring.key);
            place.zone = ring.zone;
            place.thing = ring.thing;
            place.flies = ring.flies;
            place.to[0] = m_card->across(ring.x);
            place.to[1] = m_card->down(ring.z);
            place.to[2] = (one.spot ? metresOf(contents().number("map.spotSize")) : one.impact ? metresOf(contents().number("map.impactSize")) : ring.metres) / m_card->metres;
            place.to[3] = ring.turn;
            place.turns = one.cone;
            places.push_back(place);
        }
    // Every circle keeps the mark of the page that it has. What is no longer told fades away where it was, and its mark stays there, out of sight, until another circle takes it:
    // with one less in the list all those behind it moved up, each into a mark that had just faded out or into that of another one, and came and went a few times.
    std::vector<ShownRing> rows;
    std::vector<Glide> at;
    std::vector<bool> has(now.size(), false);
    for (std::size_t i = 0; i < m_rings.size() && i < m_ringGlides.size() && i < m_goneAt.size(); ++i)
    {
        std::size_t there = 0;
        while (there < places.size() && (has[there] || places[there].key != m_ringGlides[i].key))
            ++there;
        const bool told = there < places.size();
        rows.push_back(told ? now[there] : m_rings[i]);
        rows.back().twin = m_rings[i].twin;
        at.push_back(told ? places[there] : m_ringGlides[i]);
        gone.push_back(told ? -1.0 : m_goneAt[i] < 0.0 ? m_clock : m_goneAt[i]);
        rows.back().gone = !told;
        if (told)
            has[there] = true;
    }
    const auto over = [&](std::size_t row) { return gone[row] >= 0.0 && m_clock - gone[row] > 0.6; };
    for (std::size_t i = 0, row = 0; i < now.size(); ++i)
    {
        if (has[i])
            continue;
        while (row < rows.size() && !over(row))
            ++row;
        if (row == rows.size())
        {
            rows.push_back(now[i]);
            at.push_back(places[i]);
            gone.push_back(-1.0);
        }
        else
        {
            const bool other = !rows[row].twin;
            rows[row] = now[i];
            rows[row].twin = other;             // what this mark has shown before began and ended with the same animation: under another name it begins again
            at[row] = places[i];
            gone[row] = -1.0;
        }
    }
    while (!rows.empty() && over(rows.size() - 1))
    {
        rows.pop_back();
        at.pop_back();
        gone.pop_back();
    }
    now.swap(rows);
    glides(m_ringGlides, at);
    for (std::size_t i = 0; i < now.size(); ++i)
    {
        now[i].wide = now[i].high = part(2.0 * m_ringGlides[i].to[2]);
    }
    m_goneAt.swap(gone);
    bool same = now.size() == m_rings.size();
    for (std::size_t i = 0; same && i < now.size(); ++i)
        same = now[i].wide == m_rings[i].wide && now[i].twin == m_rings[i].twin && now[i].label == m_rings[i].label && now[i].tone == m_rings[i].tone && now[i].gone == m_rings[i].gone
            && now[i].look == m_rings[i].look && now[i].tint == m_rings[i].tint && now[i].uv == m_rings[i].uv && now[i].sign == m_rings[i].sign && now[i].hole == m_rings[i].hole && now[i].atonce == m_rings[i].atonce
            && now[i].cone == m_rings[i].cone && now[i].pulse == m_rings[i].pulse && now[i].steady == m_rings[i].steady && now[i].swept == m_rings[i].swept;
    if (same)
        return;
    m_rings.swap(now);
    m_model.DirtyVariable("cardRings");
}

void Card::wayOf(const std::vector<dice::hfe::command::route::Place>& line, bool never, bool marked, std::vector<CardWay>& ways)
{
    CardWay way;
    way.air = true;
    way.never = never;
    way.marked = marked;
    for (const dice::hfe::command::route::Place& place : line)
        way.path.push_back(std::make_pair(place.x, place.z));
    if (line.size() > 1)
        ways.push_back(way);
}

void Card::waysOf(const CardRing& ring, std::vector<CardWay>& ways)
{
    namespace route = dice::hfe::command::route;
    std::vector<route::Place> path, gone, ahead;
    for (const std::pair<double, double>& at : ring.way)
    {
        route::Place place;
        place.x = static_cast<float>(at.first);
        place.z = static_cast<float>(at.second);
        path.push_back(place);
    }
    const std::vector<route::Place> line = route::legs(path, route::endOf(ring.end));
    if (route::endOf(ring.end) != route::Once)          // it comes by there again
        return wayOf(line, false, false, ways);
    route::Place now;
    now.x = static_cast<float>(ring.x);
    now.z = static_cast<float>(ring.z);
    route::split(line, route::along(line, now), gone, ahead);
    wayOf(ahead, false, false, ways);
}

// What is written below a jammed place, with the time that is left; nothing below a hole, which says it in its middle.
std::string jamCalled(const std::function<std::string(const std::string&)>& text, const CardRing& ring)
{
    const bool foe = ring.tone == "foe", hole = foe && (ring.what == "blind" || ring.what == "both");
    const std::string name = hole ? std::string() : text(!foe ? "jam." + (ring.what.empty() ? std::string("blind") : ring.what) : ring.what.empty() ? "command.foe" : "jam.foe." + ring.what);
    char time[16];
    std::snprintf(time, sizeof time, "%d:%02d", ring.seconds / 60, ring.seconds % 60);
    return name.empty() || ring.seconds <= 0 ? name : name + " \xC2\xB7 " + time;
}

bool Card::lost(double across, double down) const
{
    for (std::size_t i = 0; i < m_rings.size() && i < m_ringGlides.size(); ++i)
        if (m_rings[i].hole && !m_rings[i].gone && std::hypot(across - m_ringGlides[i].now[0], down - m_ringGlides[i].now[1]) < m_ringGlides[i].now[2])
            return true;
    return false;
}

void Card::air(const std::vector<CardRing>& all, const std::vector<CardWay>& more)
{
    std::vector<CardRing> seen;
    std::vector<CardWay> lines = more;
    for (CardRing ring : all)
    {
        if (ring.tone == "radar" && shows(Air))
            seen.push_back(ring);
        if (ring.tone == "asked" || ring.tone == "here")            // what his squad waits for, and where he comes in: that he has done himself, whatever else the map shows
            seen.push_back(ring);
        if (ring.tone == "foe")                     // nobody chooses whether the enemy jams him
        {
            ring.label = jamCalled(m_text, ring);
            seen.push_back(ring);
        }
        if (ring.tone != "drone" && ring.tone != "jam" && ring.tone != "land")
            continue;
        if (shows(Ways))
            waysOf(ring, lines);
        if (!shows(Air))
            continue;
        char text[16];
        std::snprintf(text, sizeof text, "%d:%02d", ring.seconds / 60, ring.seconds % 60);
        ring.label = ring.tone == "jam" ? jamCalled(m_text, ring) : m_text("order." + ring.tone) + " \xC2\xB7 " + text;
        seen.push_back(ring);
    }
    rings(seen);
    ways(lines, std::vector<CardMark>());
}

bool Card::pressedAt(double x, double y, bool right)
{
    if (!m_press || !m_card || m_card->metres <= 0.0)
        return false;
    // The other way round of MapCard::across and down, and of place().
    return m_press(m_card->eastOf(m_x + x * m_wide / m_zoom), m_card->northOf(m_y + y * m_high / m_zoom), right);
}

bool Card::metresAt(Rml::Event& event, double& x, double& z) const
{
    Rml::Element* const plan = element("cardMap");
    const Rml::Vector2f size = plan ? plan->GetBox().GetSize() : Rml::Vector2f(), corner = plan ? plan->GetAbsoluteOffset(Rml::BoxArea::Content) : Rml::Vector2f();
    if (!m_card || m_card->metres <= 0.0 || size.x <= 0.0f || size.y <= 0.0f)
        return false;
    const double metres = m_card->metres;                       // as in pressedAt
    const double across = m_x + (event.GetParameter<float>("mouse_x", 0.0f) - corner.x) / size.x * m_wide / m_zoom;
    const double down = m_y + (event.GetParameter<float>("mouse_y", 0.0f) - corner.y) / size.y * m_high / m_zoom;
    x = across * metres - m_card->left * metres - m_card->zoom * metres / 2.0;
    z = m_card->top * metres + m_card->zoom * metres / 2.0 - down * metres;
    return true;
}

// From the west to the east it is a line that stands, from the north to the south one that lies; over a strip it is as long as that is wide. On every map that he has, whoever is told of it.
void Card::sweepNow()
{
    ScanShow now;
    const bool on = m_live && m_card && m_card->metres > 0.0 && m_game.scanLine(now);
    put(m_sweeps, on, "cardSweeps");
    if (!on)
        return;
    const double from = !now.strip ? 0.0 : now.south ? m_card->across(now.low) : m_card->down(now.high), to = !now.strip ? 1.0 : now.south ? m_card->across(now.high) : m_card->down(now.low);
    put(m_sweepLeft, now.south ? part(from) : part(m_card->across(now.at)), "sweepLeft");
    put(m_sweepTop, now.south ? part(m_card->down(now.at)) : part(from), "sweepTop");
    put(m_sweepWide, now.south ? part(to - from) : Rml::String("0px"), "sweepWide");
    put(m_sweepHigh, now.south ? Rml::String("0px") : part(to - from), "sweepHigh");
    put(m_sweepClasses, Rml::String(std::string("cardSweep") + (now.south ? " south" : "") + (now.returns ? " returns" : "") + (now.strip ? " strip" : "")), "sweepClasses");
}

std::string Card::squareAt(double x, double z) const
{
    if (!m_card || m_card->metres <= 0.0 || m_square <= 0.0)
        return std::string();
    const double across = m_card->across(x) * m_card->metres, down = m_card->down(z) * m_card->metres;
    return across < 0.0 || down < 0.0 ? std::string() : std::string(1, static_cast<char>('A' + static_cast<int>(across / m_square) % 26)) + std::to_string(static_cast<int>(down / m_square) + 1);
}

bool Card::screenOf(double x, double z, double& left, double& top) const
{
    Rml::Element* const plan = element("cardMap");
    const Rml::Vector2f size = plan ? plan->GetBox().GetSize() : Rml::Vector2f(), corner = plan ? plan->GetAbsoluteOffset(Rml::BoxArea::Content) : Rml::Vector2f();
    if (!m_card || m_card->metres <= 0.0 || size.x <= 0.0f || size.y <= 0.0f)
        return false;
    left = corner.x + (m_card->across(x) - m_x) * m_zoom / m_wide * size.x;
    top = corner.y + (m_card->down(z) - m_y) * m_zoom / m_high * size.y;
    return true;
}

void Card::ways(const std::vector<CardWay>& ways, const std::vector<CardMark>& marks)
{
    std::vector<ShownWay> lines;
    std::vector<ShownMark> places;
    const bool there = m_card && m_card->metres > 0.0;
    m_lines = there ? ways : std::vector<CardWay>();
    for (const CardWay& way : m_lines)
    {
        ShownWay one;
        one.thin = !way.from.empty();
        one.lit = way.lit;
        one.never = way.never;
        one.air = way.air && !way.never;
        one.marked = way.marked;
        one.plan = !one.thin && !way.air;
        for (const std::pair<double, double>& point : way.path)
        {
            char text[48];
            std::snprintf(text, sizeof text, "%.5f %.5f ", m_card->across(point.first), m_card->down(point.second));
            one.path += text;
        }
        const std::pair<double, double> middle = way.path.empty() ? std::pair<double, double>() : way.path[way.path.size() / 2];
        const std::pair<double, double> before = way.path.size() == 2 ? way.path[0] : middle;       // of a straight one the middle of its line
        one.left = part(0.5 * (m_card->across(middle.first) + m_card->across(before.first)));
        one.top = part(0.5 * (m_card->down(middle.second) + m_card->down(before.second)));
        one.label = way.label;
        one.step = way.step;
        one.faint = way.faint;
        if (!way.colour.empty())
            one.colour = way.colour;
        lines.push_back(one);
    }
    for (const CardMark& mark : there ? marks : std::vector<CardMark>())
    {
        ShownMark one;
        const double size = mark.metres / m_card->metres;
        one.left = part(m_card->across(mark.x));
        one.top = part(m_card->down(mark.z));
        one.ringLeft = part(m_card->across(mark.x) - size);
        one.ringTop = part(m_card->down(mark.z) - size);
        one.wide = part(2.0 * size);
        one.ringed = mark.metres > 0.0;
        one.icon = mark.icon.empty() ? Rml::String("none") : image("images/order_" + mark.icon + ".png", "contain");
        one.bare = mark.icon.empty();
        one.label = mark.label;
        one.step = mark.step;
        one.faint = mark.faint;
        one.air = mark.air;
        places.push_back(one);
    }
    bool same = lines.size() == m_ways.size() && places.size() == m_marks.size();
    for (std::size_t i = 0; same && i < lines.size(); ++i)
        same = (lines[i].path == m_ways[i].path || lines[i].thin) && lines[i].label == m_ways[i].label && lines[i].step == m_ways[i].step && lines[i].faint == m_ways[i].faint
            && lines[i].thin == m_ways[i].thin && lines[i].lit == m_ways[i].lit && lines[i].colour == m_ways[i].colour;
    for (std::size_t i = 0; same && i < places.size(); ++i)
        same = places[i].left == m_marks[i].left && places[i].top == m_marks[i].top && places[i].icon == m_marks[i].icon && places[i].label == m_marks[i].label
            && places[i].step == m_marks[i].step && places[i].faint == m_marks[i].faint;
    if (same)
        return;
    m_ways.swap(lines);
    m_marks.swap(places);
    m_model.DirtyVariable("cardWays");
    m_model.DirtyVariable("cardMarks");
}

void Card::turnsTo(double x, double z)
{
    if (!m_card)
        return;
    m_with.clear();
    m_toX = m_card->across(x) - 0.5 * m_wide / m_toZoom;
    m_toY = m_card->down(z) - 0.5 * m_high / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
}

void Card::comesTo(int group, double x, double z, double metres)
{
    if (!m_card || m_card->metres <= 0.0)
        return;
    if (!group)
    {
        m_with.clear();
        return whole();
    }
    m_toZoom = std::max(m_toZoom, std::min(most(), metres > 0.0 ? m_card->metres / metres : 1.0));
    turnsTo(x, z);
    m_with = "@" + std::to_string(group);       // of the marks of the places; one that belongs to a flag has none, and stays where it is
    m_withNew = false;
}

void Card::goesWith(const std::string& key)
{
    if (key == m_with)
        return;
    m_with = key;
    m_withNew = !key.empty();
    if (m_with.empty() && !showFlags())
        whole();
}

void Card::showAt(double x, double z)
{
    if (!m_card)
        return;
    m_toZoom = std::max(m_toZoom, std::min(most(), 3.0));
    m_toX = m_card->across(x) - 0.5 * m_wide / m_toZoom;
    m_toY = m_card->down(z) - 0.5 * m_high / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
}

void Card::live(double nearest)
{
    m_nearest = nearest;
    Window seen;
    // A little more than the nearest, so that the wheel gets there; and it stays on until one is clearly further away.
    const double metres = nearest > 0.0 && window(seen) ? seen.metres * std::min(seen.size.x, seen.size.y) : 1.0e9;
    put(m_isLive, metres < nearest * (m_isLive ? 1.45 : 1.35), "cardIsLive");
}

void Card::span(double metres)
{
    if (!m_card || m_card->metres <= 0.0 || metres <= 0.0)
        return;
    const double x = m_toX + 0.5 * m_wide / m_toZoom, y = m_toY + 0.5 * m_high / m_toZoom;
    m_toZoom = std::max(least(), std::min(most(), m_card->metres / metres));
    m_toX = x - 0.5 * m_wide / m_toZoom;
    m_toY = y - 0.5 * m_high / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
}

bool Card::window(Window& seen) const
{
    Rml::Element* const plan = element("cardMap");
    if (!m_card || m_card->metres <= 0.0 || !plan)
        return false;
    seen.size = plan->GetBox().GetSize();
    seen.corner = plan->GetAbsoluteOffset(Rml::BoxArea::Content);
    const double side = std::min(seen.size.x, seen.size.y), metres = m_card->metres;
    if (side < 1.0)
        return false;
    seen.metres = metres / m_zoom / side;
    const double across = m_x + 0.5 * m_wide / m_zoom, down = m_y + 0.5 * m_high / m_zoom;          // as in pressedAt
    seen.x = across * metres - m_card->left * metres - m_card->zoom * metres / 2.0;
    seen.z = m_card->top * metres + m_card->zoom * metres / 2.0 - down * metres;
    return true;
}

bool Card::showFlags()
{
    Rml::Element* const plan = element("cardMap");
    if (!m_card || m_card->flags.empty() || !plan || plan->GetBox().GetSize().y < 1.0f)
        return false;
    measure();
    double left = 1.0e9, right = -1.0e9, top = 1.0e9, bottom = -1.0e9;
    for (const CardFlag& flag : m_card->flags)
    {
        left = std::min(left, flag.x);
        right = std::max(right, flag.x);
        top = std::min(top, flag.y);
        bottom = std::max(bottom, flag.y);
    }
    const double wide = right - left + 0.2, high = bottom - top + 0.2;         // room for their names
    m_toZoom = std::max(least(), std::min(most(), std::min(m_wide / wide, m_high / high)));
    m_toX = 0.5 * (left + right) - 0.5 * m_wide / m_toZoom;
    m_toY = 0.5 * (top + bottom) - 0.5 * m_high / m_toZoom;
    within(m_toZoom, m_toX, m_toY);
    m_framed[0] = m_toZoom;
    m_framed[1] = m_toX;
    m_framed[2] = m_toY;
    return true;
}

void Card::side(int team) { put(m_red, team == 1 ? 2 : 1, "cardRed"); }

void Card::letGo()
{
    if (m_pick >= 0)
        pick(-1);
    if (m_pickedLine >= 0)
        point(-1, false);
    m_pickedLine = -1;
    m_who.clear();
    put(m_picked, false, "cardPicked");
}

double Card::grownBy(const ShownFlag& flag) const
{
    const double own = flag.weight > 1 ? contents().number("map.flagLarge") : flag.weight < 1 ? contents().number("map.flagSmall") : 1.0;
    return flag.place == 2 ? std::max(own, contents().number("map.flagChosen")) : own;
}

bool Card::waves(const std::string& army)
{
    const std::string name = lowered(army);
    const auto known = m_armies.find(name);
    if (known != m_armies.end())
        return known->second;
    Rml::FileInterface* const files = Rml::GetFileInterface();
    const Rml::FileHandle file = files && !name.empty() ? files->Open("page:/images/flags/" + name + ".png") : Rml::FileHandle(0);
    if (file)
        files->Close(file);
    return m_armies[name] = file != 0;
}

void Card::flagMiddle(double& aside, double& above) const
{
    aside = contents().number("map.flagAside") * m_context.GetDensityIndependentPixelRatio();
    above = contents().number("map.flagAbove") * m_context.GetDensityIndependentPixelRatio();
}

int Card::flagAt(double x, double y, double more) const
{
    const double size = m_pixels * m_zoom;
    if (!m_card || size <= 0.0 || m_wide <= 0.0 || !m_poled)
        return -1;
    double nearest = (contents().number("map.flagSize") + more) * m_context.GetDensityIndependentPixelRatio(), aside = 0.0, above = 0.0;
    flagMiddle(aside, above);
    int flag = -1;
    for (std::size_t i = 0; i < m_card->flags.size(); ++i)
    {
        const double far = std::hypot((m_card->flags[i].x - m_x) * size + aside - x * m_wide * m_pixels, (m_card->flags[i].y - m_y) * size - above - y * m_high * m_pixels);
        if (far < nearest && !lost(m_card->flags[i].x, m_card->flags[i].y))
        {
            nearest = far;
            flag = static_cast<int>(i);
        }
    }
    return flag;
}

bool Card::pressFlag(int flag)
{
    if (!m_card || flag < 0 || flag >= static_cast<int>(m_card->flags.size()))
        return false;
    if (m_press)
    {
        m_onFlag = true;
        const bool his = m_press(m_card->flags[flag].told.x, m_card->flags[flag].told.z, false);
        m_onFlag = false;
        if (his)
            return true;
    }
    m_game.say("press");
    m_hover = -1;
    // Where one can come into the game a press says so; the next one takes another place there, or tells about the flag.
    if (m_choosePlace && flag < static_cast<int>(m_groupsAt.size()) && !m_groupsAt[flag].empty())
    {
        const std::vector<int>& groups = m_groupsAt[flag];
        const std::size_t now = std::find(groups.begin(), groups.end(), m_group) - groups.begin();
        if (now == groups.size() || groups.size() > 1)
        {
            letGo();
            m_choosePlace(groups[now == groups.size() ? 0 : (now + 1) % groups.size()]);
            return true;
        }
    }
    const bool again = flag == m_pick;
    letGo();
    if (!again)
        pick(flag);
    return true;
}

void Card::tagged(const std::string& key, const std::string& name)
{
    if (key != m_tagKey)
    {
        m_tagKey = key;
        put(m_tagging, false, "cardTagging");   // the rings begin anew
    }
    put(m_tagName, Rml::String(name), "cardTagName");
}

int Card::markAt(double x, double y) const
{
    const double size = m_pixels * m_zoom, ratio = m_context.GetDensityIndependentPixelRatio();
    if (size <= 0.0 || m_wide <= 0.0)
        return -1;
    double nearest = contents().number("map.pressWithin") * ratio;
    int mark = -1;
    for (std::size_t i = 0; i < m_glides.size() && i < m_people.size() && i < m_persons.size(); ++i)
    {
        if (m_persons[i].id.empty() || m_glides[i].alpha < 0.1 || lost(m_glides[i].now[0], m_glides[i].now[1]))
            continue;                           // there is nothing to tell about it, or it is not seen
        const double left = (m_glides[i].now[0] - m_x) * size + m_glides[i].aside[0] - x * m_wide * m_pixels;
        const double top = (m_glides[i].now[1] - m_y) * size + m_glides[i].aside[1] - y * m_high * m_pixels, far = std::hypot(left, top);
        if (far < nearest)
        {
            nearest = far;
            mark = static_cast<int>(i);
        }
    }
    return mark;
}

void Card::rounds(bool on, double x, double z)
{
    m_rounds = on && m_card != nullptr;
    if (m_rounds)
    {
        m_roundAt[0] = m_card->across(x);
        m_roundAt[1] = m_card->down(z);
    }
    nears();
}

void Card::nears()
{
    const int flag = m_pointed ? flagAt(m_pointAt[0], m_pointAt[1]) : -1;
    const int mark = m_pointed && !m_dragged && !m_placing && m_aims <= 0.0 && (flag < 0 || flag == m_pick) ? markAt(m_pointAt[0], m_pointAt[1]) : -1;
    m_nearKey = mark >= 0 ? keyOf(m_persons[mark]) : std::string();
    put(m_nearing, mark >= 0 || m_rounds, "cardNearing");
}

void Card::pickPerson(int place)
{
    if (place < 0 || place >= static_cast<int>(m_persons.size()) || m_persons[place].id.empty())
        return;
    m_game.say("press");
    const std::string who = m_persons[place].id == m_who ? std::string() : m_persons[place].id;
    letGo();
    m_who = who;
    if (m_card && !who.empty())
        put(m_pickedLeft, (m_card->across(m_persons[place].x) - m_x) * m_zoom / m_wide > 0.5, "cardPickedLeft");
    tellPerson();
}

void Card::tellPerson()
{
    const CardPerson* one = nullptr;
    for (const CardPerson& person : m_persons)
        if (!m_who.empty() && person.id == m_who)
            one = &person;
    if (!one)                                   // he has died, or left
    {
        if (!m_who.empty())
            letGo();
        return;
    }
    for (std::size_t i = 0; i < m_everyone.size() && i < m_persons.size(); ++i)
        if (m_everyone[i].picked != (m_persons[i].id == m_who))
        {
            m_everyone[i].picked = !m_everyone[i].picked;
            m_everyone[i].dress();
        }
    showPeople();
    put(m_brief, true, "cardBrief");
    put(m_picked, true, "cardPicked");
    put(m_pickedName, Rml::String(one->name.compare(0, 1, "\x1f") == 0 ? m_text(one->name.substr(1)) : one->name), "pickedName");      // a word of the pages
    put(m_pickedState, Rml::String(one->state), "pickedState");
    put(m_pickedIcon, image(one->icon, "contain"), "pickedIcon");
    std::vector<ShownFact> facts;
    if (one->health >= 0.0)
        facts.push_back({ m_text("who.life"), std::to_string(static_cast<int>(100.0 * std::min(1.0, one->health) + 0.5)) + " %" });
    for (const auto& fact : one->facts)
        facts.push_back({ m_text(fact.first), fact.second });
    bool same = facts.size() == m_pickedFacts.size();
    for (std::size_t i = 0; same && i < facts.size(); ++i)
        same = facts[i].label == m_pickedFacts[i].label && facts[i].value == m_pickedFacts[i].value;
    if (!same)
    {
        m_pickedFacts.swap(facts);
        m_model.DirtyVariable("pickedFacts");
    }
    for (int t = 0; t < 2; ++t)
        if (!m_pickedVehicles[t].empty())
        {
            m_pickedVehicles[t].clear();
            m_model.DirtyVariable(t ? "pickedVehicles2" : "pickedVehicles1");
        }
}

// Of the mod's files: how many of it a side has, and what has to happen for the next one.
void Card::pickVehicle(int line, double x)
{
    if (!m_card || line < 0 || line >= static_cast<int>(m_card->vehicles.size()))
        return;
    m_pickedLine = line;
    m_line = -2;
    point(line, true);
    const CardVehicle& one = m_card->vehicles[line];
    int count = 0;
    std::string flags, delays;
    for (const CardVehicle& alike : m_card->vehicles)
    {
        if (alike.team != one.team || alike.name != one.name || alike.icon != one.icon || alike.later != one.later)
            continue;
        count += alike.count;
        const std::string delay = delayOf(alike.soonest, alike.latest, m_text("card.once"));
        if (!delay.empty() && delays.find(delay) == std::string::npos)
            delays += (delays.empty() ? "" : ", ") + delay;
        for (const int flag : alike.flags)
            if (flag >= 0 && flag < static_cast<int>(m_card->flags.size()) && flags.find(m_card->flags[flag].name) == std::string::npos)
                flags += (flags.empty() ? "" : ", ") + shortName(m_card->flags[flag].name);
    }
    put(m_brief, true, "cardBrief");
    put(m_pickedLeft, x > 0.5, "cardPickedLeft");
    put(m_pickedName, Rml::String(nameOf(one)), "pickedName");
    put(m_pickedIcon, image(one.icon, "contain"), "pickedIcon");
    put(m_pickedState, Rml::String(one.team ? teamName(m_card->team[one.team - 1]) : m_text("card.nobody")), "pickedState");
    m_pickedFacts.clear();
    m_pickedFacts.push_back({ m_text("card.howMany"), std::to_string(count) });
    if (!delays.empty())
        m_pickedFacts.push_back({ m_text("card.comesBack"), delays });
    if (!flags.empty())
        m_pickedFacts.push_back({ m_text(one.later ? "card.with" : "card.at"), flags });
    m_model.DirtyVariable("pickedFacts");
    for (int t = 0; t < 2; ++t)
    {
        m_pickedVehicles[t].clear();
        m_model.DirtyVariable(t ? "pickedVehicles2" : "pickedVehicles1");
    }
    put(m_picked, true, "cardPicked");
}

void Card::aimAt(double across, double down)
{
    m_aimAt[0] = across;
    m_aimAt[1] = down;
    const double size = m_card && m_card->metres > 0.0 ? m_aims / m_card->metres : 0.0;
    // A strip goes from one end of the level to the other, and only its width goes with the pointer.
    put(m_aimLeft, part(m_strip == EastBand ? 0.0 : across - size), "aimLeft");
    put(m_aimTop, part(m_strip == SouthBand ? 0.0 : down - size), "aimTop");
    put(m_aimWide, part(m_strip == EastBand ? 1.0 : 2.0 * size), "aimWide");
    put(m_aimHigh, part(m_strip == SouthBand ? 1.0 : 2.0 * size), "aimHigh");
    if (m_strip != NoBand)
    {
        put(m_aimSpotLeft, m_strip == EastBand ? part(across) : Rml::String("50%"), "aimSpotLeft");
        put(m_aimSpotTop, m_strip == SouthBand ? part(down) : Rml::String("50%"), "aimSpotTop");
        put(m_aimTold, Rml::String(std::to_string(static_cast<int>(2.0 * m_aims + 0.5)) + " m"), "aimTold");
        return;
    }
    put(m_aimTold, m_snapped ? Rml::String(m_snapTold) : Rml::String(std::to_string(static_cast<int>(m_aims + 0.5)) + " m"), "aimTold");
    const double frame = m_high * m_pixels, room = 24.0 * m_context.GetDensityIndependentPixelRatio(), reach = size * m_zoom * m_pixels;
    const double y = (down - m_y) * m_zoom * m_pixels;
    const bool below = frame <= 0.0 || y + reach + room <= frame, above = y - reach - room >= tools();
    put(m_aimAbove, !below && above, "aimAbove");
    put(m_aimInside, !below && !above, "aimInside");
}

// A cone: it stands there from now on, and he turns it. Else it goes along with the pointer again.
void Card::aimFrom(bool fixed, double x, double z)
{
    m_aimFixed = fixed;
    if (fixed && m_card)
        aimAt(m_card->across(x), m_card->down(z));
}

void Card::snaps(const std::string& key, const std::string& told)
{
    m_snap = key;
    m_snapTold = told;
    const bool snapped = m_aims > 0.0 && std::any_of(m_glides.begin(), m_glides.end(), [&](const Glide& one) { return !key.empty() && one.key == key; });
    if (m_snapped && !snapped && m_pointed)     // back to the pointer
    {
        put(m_snapped, false, "aimSnapped");
        aimAt(m_x + m_pointAt[0] * m_wide / m_zoom, m_y + m_pointAt[1] * m_high / m_zoom);
    }
    put(m_snapped, snapped, "aimSnapped");
}

bool Card::pointer(double& x, double& z) const
{
    if (!m_pointed || !m_card || m_card->metres <= 0.0)
        return false;
    x = m_card->eastOf(m_x + m_pointAt[0] * m_wide / m_zoom);
    z = m_card->northOf(m_y + m_pointAt[1] * m_high / m_zoom);
    return true;
}

void Card::cross(Rml::Event& event)
{
    double x, y;
    if (!m_card || m_card->metres <= 0.0 || !pointed(event, x, y) || x < 0.0 || x > 1.0 || y < 0.0 || y > 1.0)
    {
        put(m_aiming, false, "cardAiming");
        m_pointed = false;
        nears();
        return put(m_crossing, false, "cardCrossing");
    }
    m_pointAt[0] = x;
    m_pointAt[1] = y;
    m_pointed = true;
    nears();
    if (m_aims > 0.0 && m_aimFixed)
    {
        const double right = m_x + x * m_wide / m_zoom - m_aimAt[0], up = m_aimAt[1] - (m_y + y * m_high / m_zoom);
        if (std::hypot(right, up) * m_side * m_zoom > 6.0)
            m_aimHeading = (static_cast<int>(std::floor(57.2957795 * std::atan2(right, up) + 0.5)) + 360) % 360;
        put(m_aimTurn, Rml::String("rotate(" + std::to_string(m_aimHeading) + "deg)"), "aimTurn");
    }
    else if (m_aims > 0.0 && !m_snapped)
        aimAt(m_x + x * m_wide / m_zoom, m_y + y * m_high / m_zoom);
    put(m_aiming, m_aims > 0.0, "cardAiming");
    if (m_chief ? howOf(Cross) != '1' && !(howOf(Cross) == '2' && m_placing) : m_live && !m_placing)        // in a match it is for who chooses a place
        return put(m_crossing, false, "cardCrossing");
    const double across = (m_x + x * m_wide / m_zoom) * m_card->metres, down = (m_y + y * m_high / m_zoom) * m_card->metres;
    const auto metres = [](double value) { return std::to_string(static_cast<int>(std::floor(value + 0.5))) + " m"; };
    put(m_crossing, true, "cardCrossing");
    put(m_crossBeyond, x > 0.82, "crossBeyond");
    put(m_crossBelow, y > 0.93, "crossBelow");
    put(m_crossLeft, part(x), "crossLeft");
    put(m_crossTop, part(y), "crossTop");
    put(m_crossAcross, Rml::String("X " + metres(across)), "crossAcross");
    put(m_crossDown, Rml::String("Y " + metres(down)), "crossDown");
    const bool within = m_gridded && m_square > 0.0 && across >= 0.0 && down >= 0.0 && across < m_card->metres && down < m_card->metres;
    put(m_crossSquare, within ? Rml::String(1, static_cast<char>('A' + static_cast<int>(across / m_square) % 26)) + std::to_string(static_cast<int>(down / m_square) + 1)
                              : Rml::String(), "crossSquare");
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

void Card::clock(double left)
{
    const int seconds = left > 0.0 ? static_cast<int>(std::ceil(left)) : 0;
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", seconds / 60, seconds % 60);
    put(m_clockTold, seconds ? Rml::String(text) : Rml::String(), "cardClock");
    put(m_hurries, seconds > 0 && seconds <= contents().whole("clock.hurries"), "cardHurries");
}

bool Card::back(bool small)
{
    if (m_looking)
        look(-1);
    else if (m_full && small)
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
    m_game.say("press");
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
    Rml::String links;                          // to the flag that it comes with
    for (std::size_t i = 0; i < m_spots.size() && i < m_card->spots.size(); ++i)
    {
        const CardSpot& spot = m_card->spots[i];
        m_spots[i].lit = any ? spot.vehicle >= 0 && spot.vehicle < static_cast<int>(vehicles.size()) && vehicles[spot.vehicle] : m_pick >= 0 && spot.flag == m_pick;
        if (!m_spots[i].lit || spot.flag < 0 || spot.flag >= static_cast<int>(m_card->flags.size()))
            continue;
        char text[80];
        std::snprintf(text, sizeof text, "%.5f %.5f %.5f %.5f ", spot.x, spot.y, m_card->flags[spot.flag].x, m_card->flags[spot.flag].y);
        links += text;
    }
    put(m_linksLit, links, "cardLinksLit");
    for (std::size_t i = 0; i < m_flags.size(); ++i)
    {
        m_flags[i].lit = !any && static_cast<int>(i) == (m_pick >= 0 ? m_pick : m_glanced);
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
    put(m_pointing, any || m_pick >= 0 || m_glanced >= 0, "cardPointing");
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
        if (m_inset)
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
    else if (m_pick < 0 && before >= 0 && !m_live)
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
    put(m_picked, m_pick >= 0 || m_pickedLine >= 0 || !m_who.empty(), "cardPicked");
    if (m_pick < 0)
        return;                                 // the words stay while they fade
    put(m_brief, false, "cardBrief");
    const CardFlag& one = m_card->flags[m_pick];
    const auto with = [this](const char* name, const std::string& what) {
        std::string text = m_text(name);
        if (text.find('#') != std::string::npos)
            text.replace(text.find('#'), 1, what);
        return Rml::String(text);
    };
    if (m_pick != before)
    {
        // The words are on the side where the flag is not. In a match the map stays where he has put it: the next place that he wants is still below his hand.
        put(m_pickedLeft, (m_live ? (one.x - m_x) * m_zoom / m_wide : one.x) > 0.5, "cardPickedLeft");
        if (!m_live)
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
    m_side = side / m_context.GetDensityIndependentPixelRatio();
    m_pixels = side;
    const bool close = m_card && m_card->metres > 0.0 && m_side * m_toZoom / m_card->metres >= contents().number("map.closeFrom");
    if (close != m_close)
    {
        m_close = close;
        lay();
    }
    put(m_near, stocked(), "cardNear");
    put(m_detailed, m_side * m_toZoom >= contents().number("map.standsFrom"), "cardDetailed");
    const double wide = size.x / side, high = size.y / side;
    if (std::fabs(wide - m_wide) + std::fabs(high - m_high) >= 0.001)
    {
        const bool framed = m_framed[0] > 0.0 && m_toZoom == m_framed[0] && m_toX == m_framed[1] && m_toY == m_framed[2];
        // The middle of what is seen stays there.
        m_x += (m_wide - wide) / 2.0 / m_zoom;
        m_toX += (m_wide - wide) / 2.0 / m_toZoom;
        m_y += (m_high - high) / 2.0 / m_zoom;
        m_toY += (m_high - high) / 2.0 / m_toZoom;
        m_wide = wide;
        m_high = high;
        within(m_toZoom, m_toX, m_toY);
        if (framed)                         // nobody has moved it: the page has only now its full width
            showFlags();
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

std::vector<std::pair<int, int>> Card::standsAt(int flag, bool all) const
{
    std::vector<std::pair<int, int>> found;
    if (!m_card || flag < 0 || flag >= static_cast<int>(m_card->flags.size()) || !m_card->flags[flag].team)
        return found;
    std::vector<int> counts(m_card->vehicles.size());
    for (const CardSpot& spot : m_card->spots)      // each place has a vehicle for either side, and the flag may have been taken since the start
        if (spot.flag == flag && spot.team == m_card->flags[flag].team && spot.sort == Driven && spot.vehicle >= 0 && spot.vehicle < static_cast<int>(counts.size())
            && (all || shows(spot.heavy ? Vehicles : Light)))
            ++counts[spot.vehicle];
    for (std::size_t i = 0; i < counts.size(); ++i)
        if (counts[i])
            found.push_back({ static_cast<int>(i), counts[i] });
    return found;
}

// Beside its flag, where it covers neither another flag nor another name: to the right, to the left, below or above. One that finds no place comes with
// the mouse. Where one is going to come in is told in any case, and first. As what is seen will be; `size` is that of the frame.
void Card::settleNames(Rml::Element& plan, const Rml::Vector2f& size)
{
    // The chosen one has larger letters than the others.
    Rml::Element* const mark = plan.QuerySelector(".cardFlag.chosen .cardName");
    Rml::Element* const other = plan.QuerySelector(".cardFlag:not(.chosen) .cardName");
    Rml::Element* const name = other ? other : mark;
    m_nameBoxes.clear();
    if (!name || !m_card)
        return;                                 // not on the page yet, or not wanted
    const double side = std::min(size.x, size.y) * m_toZoom, dp = m_context.GetDensityIndependentPixelRatio(), tall = name->GetComputedValues().line_height().value;
    const bool stock = stocked();
    struct Taken { double x0, y0, x1, y1; };
    const auto meets = [](const Taken& one, const Taken& other) {
        return one.x0 < other.x1 + 2.0 && other.x0 < one.x1 + 2.0 && one.y0 < other.y1 + 1.0 && other.y0 < one.y1 + 1.0;
    };
    const std::size_t count = std::min(m_flags.size(), m_card->flags.size());
    if (m_sides.size() != count)
        m_sides.assign(count, -1);
    if (m_tags.size() != count)
        m_tags.assign(count, std::make_pair(Rml::String(), Rml::String()));
    const double disc = contents().number("map.flagSize"), thing = contents().number("map.thingSize"), broad = contents().number("map.nameWidth");
    double aside = 0.0, above = 0.0;
    flagMiddle(aside, above);
    std::vector<Taken> discs(count), words, marks;
    for (const Glide& one : m_placeGlides)      // his leader, or a vehicle that one can come in with: its mark lies over the names
    {
        const double x = (one.to[0] - m_toX) * side, y = (one.to[1] - m_toY) * side, half = 13.0 * dp;
        marks.push_back({ x - half, y - half, x + half, y + half });
    }
    std::vector<bool> away(count);
    std::vector<std::size_t> order(count);
    m_nameBoxes.resize(count);
    const auto rank = [&](std::size_t i) { return m_flags[i].place == 2 || static_cast<int>(i) == m_pick ? 0 : m_card->flags[i].base ? 1 : 2; };
    for (std::size_t i = 0; i < count; ++i)
    {
        const double grown = grownBy(m_flags[i]), half = grown * disc * dp;         // larger or smaller, but on the same foot
        const double x = (m_card->flags[i].x - m_toX) * side + grown * aside, y = (m_card->flags[i].y - m_toY) * side - grown * above;
        discs[i] = { x - half, y - half, x + half, y + half };
        away[i] = x < 0.0 || y < 0.0 || x > size.x || y > size.y;
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return rank(a) < rank(b); });
    bool changed = false;
    for (const std::size_t i : order)
    {
        ShownFlag& one = m_flags[i];
        const bool chosen = one.place == 2;
        const double head = tall + (chosen ? 6.0 * dp : 0.0), gap = (discs[i].x1 - discs[i].x0) / 2.0 + 3.0 * dp;
        const double plain = Rml::ElementUtilities::GetStringWidth(chosen && mark ? mark : name, one.name) + (chosen ? 20.0 : 3.0) * dp;
        const double x = (discs[i].x0 + discs[i].x1) / 2.0, y = (discs[i].y0 + discs[i].y1) / 2.0;
        const bool stocked = stock && !one.things.empty();
        int at = -1, second = -1;
        bool bare = false;
        Taken taken = { 0.0, 0.0, 0.0, 0.0 };
        const int before = m_sides[i];
        const double air = before == -2 ? 8.0 * dp : 0.0;           // one that had no room comes back once it has some to spare, and does not come and go
        const auto tries = [&](int turn, int way) {                 // with what waits there, or else the name alone
            const double wide = turn ? plain : std::max(plain, (12.0 + thing * one.things.size()) * dp), high = turn ? head : head + 26.0 * dp;
            const Taken places[] = { { x + gap, y - head / 2.0, x + gap + wide, y - head / 2.0 + high }, { x - gap - wide, y - head / 2.0, x - gap, y - head / 2.0 + high },
                                     { x - wide / 2.0, y + gap, x + wide / 2.0, y + gap + high }, { x - wide / 2.0, y - gap - high, x + wide / 2.0, y - gap } };
            const Taken& here = places[way];
            if (here.x0 < 1.0 || here.y0 < 1.0 || here.x1 > size.x - 1.0 || here.y1 > size.y - 1.0)
                return false;
            if (second < 0)
            {
                second = way;
                taken = here;
            }
            const Taken wider = { here.x0 - air, here.y0 - air, here.x1 + air, here.y1 + air };
            bool free = std::none_of(words.begin(), words.end(), [&](const Taken& other) { return meets(wider, other); });
            for (std::size_t other = 0; free && other < count; ++other)
                free = other == i || away[other] || !meets(wider, discs[other]);
            free = free && std::none_of(marks.begin(), marks.end(), [&](const Taken& other) { return meets(wider, other); });
            if (!free)
                return false;
            at = way;
            bare = turn == 1;
            taken = here;
            return true;
        };
        // It stays on its side as long as there is room: it went over to another one and back with whatever changed around it.
        for (int turn = stocked ? 0 : 1; turn < 2 && at < 0 && !away[i] && before >= 0; ++turn)
            tries(turn, before);
        for (int turn = stocked ? 0 : 1; turn < 2 && at < 0 && !away[i]; ++turn)
            for (int way = 0; way < 4 && at < 0; ++way)
                tries(turn, way);
        if (second < 0)                         // nowhere in the frame: to the right of it, as one that comes with the mouse
            taken = { x + gap, y - head / 2.0, x + gap + plain, y + head / 2.0 };
        const bool crowded = !away[i] && at < 0 && !chosen;
        if (!away[i])
            m_sides[i] = at >= 0 ? at : crowded ? -2 : -1;
        at = at >= 0 ? at : std::max(0, second);
        if (!away[i] && !crowded)
        {
            words.push_back(taken);
            m_nameBoxes[i].x = taken.x0 - (m_card->flags[i].x - m_toX) * side;          // from its place, not from the middle of the flag
            m_nameBoxes[i].y = taken.y0 - (m_card->flags[i].y - m_toY) * side;
            m_nameBoxes[i].wide = taken.x1 - taken.x0;
            m_nameBoxes[i].high = taken.y1 - taken.y0;
        }
        // Its element is as wide as any name, and lies with that side at the flag which is next to it.
        const int beside = at >= 0 ? at : std::max(0, second);
        const auto placed = [dp](double value) { char text[24]; std::snprintf(text, sizeof text, "%.1fdp", value / dp); return Rml::String(text); };
        const Rml::String left = placed((beside == 0 ? taken.x0 : beside == 1 ? taken.x1 - broad * dp : (taken.x0 + taken.x1 - broad * dp) / 2.0) - (m_card->flags[i].x - m_toX) * side),
                          top = placed(taken.y0 - (m_card->flags[i].y - m_toY) * side);
        if (!away[i])
            m_tags[i] = std::make_pair(left, top);
        changed = changed || (!away[i] && (left != one.tagLeft || top != one.tagTop));
        if (!away[i])
        {
            one.tagLeft = left;
            one.tagTop = top;
        }
        changed = changed || at != one.at || away[i] != one.away || crowded != one.crowded || bare != one.bare;
        one.at = at;
        one.away = away[i];
        one.crowded = crowded;
        one.bare = bare;
    }
    if (changed)
        m_model.DirtyVariable("cardFlags");
    m_namesSettled = true;
    m_namesFor = size;
    m_namesZoom = m_toZoom;
    m_namesX = m_toX;
    m_namesY = m_toY;
}

void Card::glance(double seconds)
{
    const bool may = m_card && m_hover >= 0 && m_hover < static_cast<int>(m_card->flags.size()) && m_pick < 0 && m_pickedLine < 0 && m_who.empty() && !m_held && !m_open;
    m_hoverFor += seconds;
    const int wanted = may ? m_hover : -1;
    if (wanted != m_glanced && m_hoverFor >= (wanted < 0 ? 0.08 : 0.16))
    {
        m_glanced = wanted;
        m_glancedAt = 0.0;
        if (m_card)
            light(std::vector<bool>(m_card->vehicles.size()));
        put(m_glancing, wanted >= 0, "cardGlancing");
    }
    m_glancedAt -= seconds;
    if (m_glanced >= 0 && m_glancedAt <= 0.0)
    {
        m_glancedAt = 0.25;                     // it counts down there
        tellFlag(m_glanced);
    }
}

// Whose it is, whether one can come in there, and what waits there: on this computer's own server as it is now, or else as the files of the level say.
void Card::tellFlag(int flag)
{
    const CardFlag& one = m_card->flags[flag];
    const auto with = [this](const char* name, const std::string& what) {
        std::string text = m_text(name);
        if (text.find('#') != std::string::npos)
            text.replace(text.find('#'), 1, what);
        return text;
    };
    put(m_glanceName, Rml::String(one.name), "glanceName");
    const std::string state = one.team ? with(one.base ? "card.baseOf" : "card.heldBy", teamName(m_card->team[one.team - 1])) : m_text("card.nobody");
    put(m_glanceState, Rml::String(state), "glanceState");
    put(m_glanceComes, m_flags[flag].place != 0, "glanceComes");
    const int weighs = static_cast<int>(100.0 * one.share + 0.5);
    put(m_glanceWeighs, weighs > 0 ? Rml::String(with("card.weighs", std::to_string(weighs))) : Rml::String(), "glanceWeighs");
    std::vector<ShownVehicle> things;
    std::vector<int> counts;
    for (const std::pair<int, int>& here : standsAt(flag, true))     // whatever the map itself shows: here he has asked
    {
        const CardVehicle& vehicle = m_card->vehicles[here.first];
        ShownVehicle shown;
        shown.name = nameOf(vehicle);
        shown.icon = image(vehicle.icon, "contain");
        shown.line = here.first;
        std::size_t place = 0;
        while (place < things.size() && (things[place].name != shown.name || things[place].icon != shown.icon))
            ++place;
        if (place == things.size())
        {
            things.push_back(shown);
            counts.push_back(0);
        }
        counts[place] += here.second;
    }
    for (std::size_t i = 0; i < things.size(); ++i)
    {
        const CardVehicle& vehicle = m_card->vehicles[things[i].line];
        const CardReady* now = nullptr;
        for (const CardReady& ready : m_ready)
            if (ready.flag == one.told.id && (ready.name == vehicle.name || (!now && ready.icon == vehicle.icon)))
                now = &ready;
        things[i].later = now && !now->ready;
        things[i].count = !now ? "\xC3\x97 " + std::to_string(counts[i]) : now->ready == 1 ? m_text("card.readyOne") : now->ready ? with("card.ready", std::to_string(now->ready))
                        : now->next >= 0.0 ? with("card.readyIn", std::to_string(static_cast<int>(std::ceil(now->next)))) : m_text("card.away");
    }
    const std::size_t glanced = static_cast<std::size_t>(std::max(1, contents().whole("map.glanced")));
    if (things.size() > glanced)
    {
        const std::size_t more = things.size() - glanced + 1;
        things.resize(glanced);
        things.back() = ShownVehicle();
        things.back().name = with("card.more", std::to_string(more));
        things.back().icon = "none";
    }
    bool same = things.size() == m_glanceThings.size();
    for (std::size_t i = 0; same && i < things.size(); ++i)
        same = things[i].name == m_glanceThings[i].name && things[i].count == m_glanceThings[i].count && things[i].icon == m_glanceThings[i].icon && things[i].later == m_glanceThings[i].later;
    const double high = (m_glanceComes ? 79.0 : 62.0) + (m_glanceWeighs.empty() ? 0.0 : 17.0) + 25.0 * static_cast<double>(things.size());
    if (!same)
    {
        m_glanceThings.swap(things);
        m_model.DirtyVariable("glanceThings");
    }
    // On the side where there is room, and never over the flag itself.
    const double wide = m_side * m_wide, tall = m_side * m_high, x = (one.x - m_x) * m_zoom * m_side + contents().number("map.flagAside"),
                 y = (one.y - m_y) * m_zoom * m_side - contents().number("map.flagAbove"), gap = contents().number("map.flagSize") * grownBy(m_flags[flag]) + 4.0,
                 words = contents().number("map.glanceWidth");
    const bool left = x + gap + words > wide - 4.0 && x - gap - words > 0.0;
    const auto dp = [](double value) { return Rml::String(std::to_string(static_cast<int>(std::floor(value + 0.5))) + "dp"); };
    put(m_glanceLeft, dp(left ? x - gap - words : std::max(4.0, std::min(wide - words - 4.0, x + gap))), "glanceLeft");
    put(m_glanceTop, dp(std::max(4.0, std::min(tall - high - 4.0, y - high * 0.6))), "glanceTop");
}

// By equal parts of the ground that is seen, so that the point which was zoomed to stays below the pointer on the way.
void Card::move(double seconds)
{
    m_clock += seconds;
    if (m_fresh)                                // the first step of a page is as long as no page was open
    {
        m_fresh = false;
        m_loadedAt = m_clock;
    }
    if (m_most < m_everyone.size())             // and all of them where nothing is to move
    {
        m_most += seconds >= 1.0 ? m_everyone.size() : 16;
        showPeople();
    }
    readPhotos();
    measure();
    travel(seconds);
    follow();
    shift();
    moveAll();
    standInSnow();
    traceMarks();
    m_snowFor += seconds;
    if (m_snows && m_snowFor > 0.045)
    {
        m_snowFor = 0.0;
        m_snow = (m_snow + 3) % 8;
        m_model.DirtyVariable("cardSnow");
    }
    m_clearFor += seconds;
    if (m_snows && !m_jammed && m_clearFor > 0.7)       // it has faded away
    {
        m_snows = false;
        m_model.DirtyVariable("cardSnows");
    }
    slide(seconds);
    trimRulers();
    glance(seconds);
}

// With OPENBF2_MENU_TRACE, once a second: how far the marks are drawn from those whom they stand for. A picture cannot tell.
void Card::traceMarks()
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    const double size = m_pixels * m_zoom;
    if (!s_tells || m_followed.empty() || !m_card || size <= 0.0)
        return;
    for (const Glide* const one : m_followed)
        if (one->live && one->element && !one->contact)
        {
            const double part = one->zone ? one->now[2] : 0.0;      // of a circle it is the corner
            const double far = m_card->metres * std::hypot((one->told[0] - one->aside[0]) / size + part - one->to[0], (one->told[1] - one->aside[1]) / size + part - one->to[1]);
            if (far > m_traceFar)
            {
                if (far > 5.0)
                    std::fprintf(stderr, "ModernMenu: mark %s at %.3f: drawn %.4f %.4f, now %.4f %.4f, from %.4f %.4f, to %.4f %.4f, set out %.3f for %.3f, last %.3f, aside %.1f %.1f, zoom %.2f\n",
                                 one->key.c_str(), m_clock, one->told[0] / size, one->told[1] / size, one->now[0], one->now[1], one->from[0], one->from[1], one->to[0], one->to[1],
                                 one->at, one->lasts, one->drawn, one->aside[0], one->aside[1], m_zoom);
                m_traceFar = far, m_traceWho = one->key;
            }
        }
    if (m_clock - m_traceAt < 1.0)
        return;
    std::map<std::string, std::pair<double, double>> now;
    int moved = 0;
    double most = 0.0;
    for (const Glide* const one : m_followed)
        if (one->live && !one->contact)
        {
            now[one->key] = std::make_pair(one->to[0], one->to[1]);
            const auto before = m_traceFrom.find(one->key);
            const double way = before == m_traceFrom.end() ? 0.0 : m_card->metres * std::hypot(one->to[0] - before->second.first, one->to[1] - before->second.second);
            moved += way > 0.5;
            most = std::max(most, way);
        }
    std::fprintf(stderr, "ModernMenu: marks: %d followed, %d of them went on, up to %.1f m in %.1f s; drawn %.2f m from their place at most (%s)\n", static_cast<int>(now.size()), moved, most,
                 m_clock - m_traceAt, m_traceFar, m_traceWho.c_str());
    m_traceFrom.swap(now);
    m_traceAt = m_clock;
    m_traceFar = 0.0;
}

// Where it is seen from.
void Card::travel(double seconds)
{
    double step[2] = { 0.0, 0.0 };
    m_game.mapWalk(step[0], step[1]);
    if ((step[0] != 0.0 || step[1] != 0.0) && !m_held)          // most of the frame in a second, however close it is
    {
        m_with.clear();
        m_glideX = m_glideY = 0.0;
        m_toX += step[0] * 0.9 * seconds * m_wide / m_toZoom;
        m_toY += step[1] * 0.9 * seconds * m_wide / m_toZoom;
        within(m_toZoom, m_toX, m_toY);
    }
    if (!m_with.empty() && !m_held)
        for (const Glide& one : m_with[0] == '@' ? m_placeGlides : m_glides)
            if (one.key == (m_with[0] == '@' ? m_with.substr(1) : m_with))
            {
                if (m_withNew)
                    m_toZoom = std::max(m_toZoom, std::min(most(), 3.0));
                m_withNew = false;
                m_glideX = m_glideY = 0.0;
                m_toX = one.now[0] - 0.5 * m_wide / m_toZoom;
                m_toY = one.now[1] - 0.5 * m_high / m_toZoom;
                within(m_toZoom, m_toX, m_toY);
                break;
            }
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
    put(m_inset, m_full ? m_zoomed : shows(Inset) && (m_zoomed || (m_card && m_card->zoom > 1.2)), "cardInset");
    char times[16];
    std::snprintf(times, sizeof(times), m_zoom < 1.05 || std::fabs(m_zoom - std::floor(m_zoom + 0.5)) < 0.05 ? "%.0f" : "%.1f", m_zoom);
    put(m_times, Rml::String(times), "cardTimes");
    put(m_origin, Rml::String(m_x > 0.0 || m_y > 0.0 || m_full ? "m" : "0 m"), "cardOrigin");
    put(m_sheetWidth, part(m_zoom / m_wide), "sheetWidth");
    put(m_sheetHeight, part(m_zoom / m_high), "sheetHeight");
    put(m_sheetLeft, part(-m_x * m_zoom / m_wide), "sheetLeft");        // of the rulers; the ground is seen to by shift()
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
    if (m_turn && m_turn(-turned, event.GetParameter<int>("ctrl_key", 0) != 0))
        return event.StopPropagation();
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
    m_with.clear();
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
