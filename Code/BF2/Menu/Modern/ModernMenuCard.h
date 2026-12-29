// [CHOSEN, not recovered] docs/modern-menu.md. The card of a level on a page (pages/card.rml): the loading page and that of a
// new game. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_CARD_H
#define MENU_MODERN_CARD_H

#include "ModernMenuGame.h"
#include "../../Game/Command/Route.h"

#include <RmlUi/Core.h>

#include <functional>
#include <memory>
#include <set>

namespace modernmenu {

struct ShownThing                           // that waits at a flag
{
    Rml::String icon, count;
};

struct ShownFlag
{
    Rml::String name, icon, left, top;
    int         team = 0;
    int         vehicle = -1;               // a line of the list
    bool        heavy = true, lit = false, later = false;
    bool        held = false;               // a vehicle that is the enemy's once he has the flag
    int         sort = 0;                   // CardSort
    Rml::String reachLeft = "0%", reachTop = "0%", reachAcross = "0%", reachAlong = "0%", turn = "none";     // of a flag: where it is taken
    bool        picked = false, box = false;
    Rml::String nation = "none", cloth = "none";        // the flag of who has it: a picture of it, and one that waves on its staff (images/flags)
    bool        waves = false, base = false;            // there is such a one for everybody on this map; nobody can take it
    int         weight = 1;                 // CardFlag::weight, and so many times as large it is
    Rml::String grown = "none";
    Rml::String tagLeft = "23dp", tagTop = "-18dp";     // its name, from the place
    int         place = 0;                  // 1: one can come into the game there, 2: and is going to
    int         at = 0;                     // where its name stands: 0 to the right of it, 1 to the left, 2 below, 3 above
    std::vector<ShownThing> things;         // below the name, from near
    bool        bare = false;               // no room for these, but for the name
    bool        away = false;               // the flag is out of the frame, and so is its name
    bool        crowded = false;            // no room for its name beside the others: it comes with the mouse
};

struct ShownVehicle
{
    Rml::String name, icon, count, delay;
    int         line = -1;                  // in MapCard::vehicles; in the band the first of those of that name
    bool        later = false;              // only once its flag is taken
    bool        head = false;               // the name of those that follow it
    int         team = 0;
};

struct ShownFact                            // about a flag
{
    Rml::String label, value;
};

struct ShownChoice                          // of what is on the map: yes or no, or never, from close by, always; `head`: the name of what follows
{
    Rml::String name, label, never, closeBy, always;
    bool        on = true, three = false, head = false;
    int         how = 0;
};

struct ShownTile                            // of the ground beside the square of the card: its hatching
{
    Rml::String left, top, picture;
};

struct ShownPhoto
{
    Rml::String image, number;
    bool        chosen = false;             // the one that has the screen
};

struct ShownPlace                           // where the player can come into the game
{
    Rml::String left, top, icon = "none";
    bool        chosen = false, open = true, leader = false, carried = false;
};

struct ShownPerson                          // on the page of his squad: where they are
{
    Rml::String left, top, label, icon = "none";
    Rml::String colour = "#ffffff", aside = "0dp";          // aside: of a Duty, beside those that hang there as well
    int         kind = 0;                   // CardPerson::Kind
    bool        picked = false, lit = false, chief = false;
    bool        role = false, pale = false; // of what he looks for (Card::roles); not of that, while he looks for something
    bool        beyond = false;             // near the right edge of the map: what is written there goes to the left
    bool        turns = false;
    int         tone = 0;
    Rml::String told;                       // CardPerson::word
    // All that the page says about him with a class: one word of the page for each had it read 24 little expressions for everybody on the map.
    Rml::String classes = "cardPerson";
    void dress();
};

// limit: a line alone; foe: what the enemy jams; hole: likewise, and it blinds them there: nothing of the map is seen in it; drone: it looks, and its beam goes round; fire: shells
// fall there; gone: it fades away; sign: the time that a hole has left
struct ShownRing { Rml::String left, top, wide, high, label, tone, icon = "none", look, uv, ground, tint, sign; double share = -1.0, rate = 12.0; int frames = 1; bool shield = false, decoys = false; bool hole = false, atonce = false, limit = false, jam = false, foe = false, drone = false, radar = false, swept = false, fire = false, land = false, ship = false, goal = false, asked = false, here = false, gone = false, cone = false, pulse = false, steady = false, spot = false, impact = false, twin = false; };

struct ShownWay { Rml::String path, left, top, label, colour = "#bfe0ff"; int step = 0; bool faint = false, thin = false, lit = false, air = false, never = false, plan = true, marked = false; };      // left, top: of the label, in its middle

// Where something on the map was, is shown now and is going to be, in parts of the map: the match is looked at a few times in a second, and drawn with every picture.
struct Glide : MapMotion
{
    std::string key;
    int    player = CardStand::kNobody;     // of CardPerson
    unsigned int thing = 0, contact = 0;
    int    zone = 0;                        // of a circle: CardRing::zone
    int    flies = 0;                       // likewise
    double alpha = 1.0, alphaTold = -1.0;   // CardPerson::alpha, and what the mark of the page has been told; below 0: nothing
    bool   turns = false, live = false;     // live: it has been seen with the last picture
    const void* element = nullptr;          // that it has been told to last, and what
    double told[3] = { 0.0, 0.0, 0.0 };
    double grownTold = 1.0;                 // of a circle: how much of its box it fills on its way to another width
    const void* label = nullptr;            // of a zone: what is written below it
    double aside[2] = { 0.0, 0.0 };         // pixels that this, or the number of a squad, is moved by to be read; it slides there
    int    asideTold[2] = { 0, 0 };
    bool   hides = false;                   // the zone is out of sight, and so is that
    bool   beamed = false;                  // the match has said where its beam is: once it says so no more, that stays where it was
};

struct ShownMark { Rml::String left, top, icon = "none", label, wide = "0%", ringLeft = "0%", ringTop = "0%"; int step = 0; bool bare = false, ringed = false, faint = false, air = false; };

struct ShownFeed                            // FeedLine
{
    Rml::String who, whom, icon = "none", word, tones;      // tones: the classes of its line
    bool        radio = false;
};

struct ShownLine                            // of the grid
{
    Rml::String place, middle, name, metres;  // `metres` from the corner to where the square begins; empty at the corner
};

// What is written below a jammed place, with the time that is left; nothing below a hole, which says it in its middle.
std::string jamCalled(const std::function<std::string(const std::string&)>& text, const CardRing& ring);

struct CardRole                             // a class, or a kind of vehicle: whoever looks for it has it stand out on the map, and the rest of his side go pale
{
    std::string id, name, icon;             // id: CardPerson::role
    int         count = 0;
    bool        ride = false;
};
struct ShownRole { Rml::String icon = "none", count; bool on = false; };

class Card
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    Card(Game& game, Rml::Context& context, Text text) : m_game(game), m_context(context), m_text(std::move(text)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    // Before every frame. `percent` is that of the server's tickets.
    void show(const std::shared_ptr<const MapCard>& card, int percent);
    void move(double seconds);              // since the last picture: what it was zoomed to is reached in a moment
    // On the spawn page: where one can come into the game, and what a click on one of them does.
    void beside(double& x, double& y, std::vector<int>& there) const;       // a mark that comes upon that of a flag goes to its edge
    void places(const std::vector<SpawnPlace>& places, int chosen, const std::function<void(int group)>& choose);
    void people(const std::vector<CardPerson>& people);
    // Before a page with this card is read. Its marks come with the next pictures, some with each: 160 of them at once held the game up.
    void begins();
    void rings(const std::vector<CardRing>& rings);
    // more: lines of the page itself
    void air(const std::vector<CardRing>& rings, const std::vector<CardWay>& more = std::vector<CardWay>());           // likewise on the maps of who does not command, as he wants to have it: their labels, and the ways that they fly along
    static void waysOf(const CardRing& ring, std::vector<CardWay>& ways);          // what is still ahead of it
    static void wayOf(const std::vector<dice::hfe::command::route::Place>& line, bool never, bool marked, std::vector<CardWay>& ways);
    void labels(Rml::Element& sheet);               // of those: in the frame, and none on another or on a flag
    void makeWay(Rml::Element& sheet);              // the numbers of the squads, for each other and for the flags
    void measureWords(Rml::Element& sheet);         // m_words
    double tools() const;                           // how much of the frame is covered at its upper edge, in pixels
    void placing(bool on);                  // a press is meant for a place, and not for what is drawn there
    void jammed(bool on);                   // docs/command-assets.md: snow over it
    void loaded();                          // a page with it has just been loaded: what the enemy hides is hidden from its first picture on, and does not come slowly
    void endsAbove(const char* part);       // on the whole screen the list of vehicles ends above that part of the page, as high as it is now
    void roles(const std::vector<CardRole>& all);           // to look for, above the list of what the map shows; empty: there is nothing of that kind, and nobody is looked for
    bool seeks(const CardPerson& person) const;     // he looks for his class, for that kind of vehicle, or for the class of somebody who sits in it
    // A circle goes with the pointer: so wide is what he is about to use. 0: none. Strip: to either side of it, all along the map to the east or to the south.
    enum Band { NoBand, EastBand, SouthBand };
    void aims(double metres, bool cone = false, Band band = NoBand);
    void aimFrom(bool fixed, double x = 0.0, double z = 0.0);
    int  aimHeading() const { return m_aimHeading; }
    void snaps(const std::string& key, const std::string& told);    // CardPerson::key: that circle holds on to it, and says so; empty: it goes with the pointer
    // CardPerson::key: whom he has pressed in a list. Rings go out from his mark and his name stands above it, wherever he goes and whoever stands around him; empty: nobody
    void tagged(const std::string& key, const std::string& name);
    bool onFlag() const { return m_onFlag; }        // while `presses` is asked: he has pressed the mark of a flag, and not what stands beside it
    void rounds(bool on, double x, double z);       // the ring that is about the mark that a press means goes about that place
    bool pointer(double& x, double& z) const;       // where that is on the ground, metres; false: not on the map
    // On the page of the commander: a press on the map comes first to it, with the metres there, and is an order if it says so. `right`: of that button.
    void turns(const std::function<bool(float by, bool ctrl)>& turn) { m_turn = turn; }        // the wheel over the map; false: it brings the map closer
    void presses(const std::function<bool(double x, double z, bool right)>& press) { m_press = press; }
    bool screenOf(double x, double z, double& left, double& top) const;            // where that place is on the page, pixels; false: there is no map
    static std::string colourOf(int kind);  // CardPerson::Kind
    void shownAt(const std::string& key, double& x, double& z) const;      // where the mark of CardPerson::key is drawn, which has made way for others; unchanged: it is not there
    std::string squareAt(double x, double z) const;        // "C3" of the grid
    static std::string squadColour(int squad, int own);        // the same one in a list and on the map; own: the squad of the player, 0: he is in none
    void showAt(double x, double z);        // a place in the middle, closer than now
    void turnsTo(double x, double z);       // it is in the picture afterwards, as near as the map is
    // SpawnPlace::group: so near that `metres` of the ground are seen around it, or as near as the map is already; a vehicle is followed until the map is pulled. 0: all of it again
    void comesTo(int group, double x, double z, double metres);
    void goesWith(const std::string& key);  // CardPerson::key: likewise, and along with that one until the map is pulled; empty: with nobody
    void rests();                           // another page has it from now on: all of it, at once
    void ways(const std::vector<CardWay>& ways, const std::vector<CardMark>& marks);
    double metresOf(double size) const;     // so many dp of the page, as near as the map is now
    // While something is set the left button draws on the map, and does not pull it: 0 it begins, 1 it goes on, 2 it ends there.
    // `where`: only a pull that begins at such a place; anywhere else it moves the map. Empty: everywhere.
    void draws(const std::function<void(int phase, double x, double z)>& draw, const std::function<bool(double x, double z)>& where = std::function<bool(double, double)>())
    {
        m_draw = draw;
        m_drawFrom = where;
    }
    // The level itself is seen behind the map, from above: `nearest` metres from edge to edge are the least that may be seen then. 0: only the picture.
    void live(double nearest);
    void span(double metres);               // so much of it from edge to edge, about the same middle
    struct Window { double x = 0.0, z = 0.0, metres = 0.0; Rml::Vector2f corner, size; };       // metres: of a pixel; corner and size: on the page
    bool window(Window& seen) const;
    bool isLive() const { return m_isLive; }
    bool showFlags();                       // as near as shows all of them. False: there is nothing to show yet
    void side(int team);                    // his own, which is blue then, as on the map of the game; 0: he has none, and the first side is red
    void ready(const std::vector<CardReady>& ready) { m_ready = ready; }
    bool back(bool small = true);           // from a photo or, if `small`, the map that has the screen; false: there is none
    void clock(double left);                // seconds until the round is over, in the head of the card; 0: it has no end
    bool step(int by);                      // to another one
    bool turns();                           // much of it changes at one stroke with this picture; asked once
    std::string teamName(const std::string& team) const;
    static std::string ticketsOf(const MapCard& card, int side, int percent);     // empty: not told
    // The map of a commander: it has choices of its own, and by itself it shows what he decides by. The rest comes from close by, or with a press on what he wants to
    // know more about.
    void chiefs(bool on);
    int pickedFlag() const { return m_pick; }           // the one that is told about, -1: none
    void tells(const std::vector<std::pair<std::string, std::string>>& facts);      // what the page knows of it, above the rest
    // What is drawn, each with a setting "card.<name>" or, on that map, "chief.<name>". From Stock on they are only his to choose.
    enum Layer { Hatching, Grid, Names, Inset, Vehicles, Light, Later, Assets, Guns, Delays, Poles, Reach, People, Stock, Orders, Soldiers, Rides, Enemies, Cross, Air, Ways, Feed, LayerCount };
    bool shows(Layer layer) const { return howOf(layer) == '1' || (howOf(layer) == '2' && m_close); }

private:
    char howOf(Layer layer) const { return m_options.size() > static_cast<std::size_t>(layer) ? m_options[layer] : '0'; }
    std::string settingOf(Layer layer) const;       // empty: there is no choice
    void choices();                         // the list of them
    void lay();                             // what depends on how close it is
    bool stocked() const;                   // what waits at each flag is told below its name

    void fill(const MapCard& card);
    void fillVehicles(const MapCard& card);
    std::string nameOf(const CardVehicle& vehicle);         // its own, or that of its kind
    Rml::Element* element(const char* id) const;
    void measure();                         // how large the plan is on the page
    void settleNames(Rml::Element& plan, const Rml::Vector2f& size);
    std::vector<std::pair<Rml::String, Rml::String>> m_tags;    // ShownFlag::tagLeft and tagTop, likewise
    std::vector<int> m_sides;               // ShownFlag::at of each, as they were settled last: -1 not yet, -2 there was no room for it
    std::string m_sidesOf;                  // the title of the level that they are of
    std::vector<std::pair<int, int>> standsAt(int flag, bool all) const;      // of MapCard::vehicles and how many, for who holds it
    void glance(double seconds);            // at the flag below the pointer: a few words beside it
    void tellFlag(int flag);
    void place();
    double least() const;                   // as far as one gets away: the frame, or all of the ground on the whole screen
    double most() const { return m_nearest > 0.0 && m_card && m_card->metres > m_nearest ? m_card->metres / m_nearest : m_full ? 12.0 : 6.0; }
    void within(double zoom, double& x, double& y) const;
    void whole();                           // the frame again
    void fullScreen(bool on);
    void slide(double seconds);             // the strips of the bands
    void trimRulers();
    void slideBy(int strip, int way, bool page);    // to one of its vehicles, never the middle of one
    void open(int tab);                     // 0: the map, 1: the vehicles, 2: the photos
    void look(int photo);                   // over the whole screen; -1: no longer
    void readPhotos();                      // one with each picture that is drawn: reading one takes a moment
    void letPhotosGo();                     // up to 20 MB each
    void point(int line, bool alike);       // at the vehicles of a line, or of all lines of that name; -1: at none
    void pick(int flag);                    // to read about it; -1: none
    void pickVehicle(int line, double x);   // in MapCard::vehicles; x: where it was pressed, 0 to 1 of the frame
    void tellPerson();                      // about who has been pressed, as he is now
    void feeds();                           // m_feed
    void standInSnow();
    bool lost(double across, double down) const;        // the enemy blinds him there: nothing that is on the map in that place is seen, or can be pressed
    int  markAt(double x, double y) const;  // of m_persons, whose mark is nearest to there and within reach: parts of the frame; -1: none
    int  flagAt(double x, double y, double more = 0.0) const;   // more: so many dp beside it still mean it
    double grownBy(const ShownFlag& flag) const;        // by what it weighs, and the one where he is going to come in
    bool waves(const std::string& army);    // the pages have a flag of it that waves: images/flags/<army>.png, those of the mod before ours
    std::map<std::string, bool> m_armies;
    void flagMiddle(double& aside, double& above) const;        // of a flag as it is drawn, from the place that it stands for; pixels       // likewise of the flags; within: dp from its middle
    bool pressFlag(int flag);               // false: there is nothing that he could do there
    void nears();                           // a ring about it: a press there means that one
    void pickPerson(int place);             // of m_persons
    void letGo();                           // of all of these
    void cross(Rml::Event& event);          // two lines through the pointer, and where that is
    void light(const std::vector<bool>& vehicles);      // those on the map, and the flags where they stand; none: those of the picked flag
    void goTo(const std::vector<bool>& vehicles);       // as near as shows all of them
    void goToFlag(const CardFlag& flag);    // beside the words about it
    void zoom(Rml::Event& event);
    void closer(double x, double y, double times);  // about a point of the frame, 0 to 1
    void drag(Rml::Event& event);
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }

    Game&                          m_game;
    Rml::Context&                  m_context;
    Text                           m_text;
    Rml::DataModelHandle           m_model;
    std::shared_ptr<const MapCard> m_card;
    std::string                    m_options;
    std::vector<std::string>       m_images;        // of the card that is shown, to be let go with it
    std::vector<std::string>       m_gone;          // of the one before: the last picture of it may still be drawn
    bool                           m_turns = false;
    int                            m_percent = 0;
    double                         m_zoom = 1.0, m_x = 0.0, m_y = 0.0;     // the part that is seen begins at m_x, m_y
    double                         m_toZoom = 1.0, m_toX = 0.0, m_toY = 0.0;       // where it is on the way to
    double                         m_fromX = 0.0, m_fromY = 0.0;
    double                         m_wide = 1.0, m_high = 1.0;     // the plan on the page, in sizes of its shorter side
    Glide                          m_self;                         // he himself once more, over the snow: what that mark has been told
    std::map<std::string, double>  m_jams;                         // of what jams or looks: the most seconds that it has had left
    double                         m_framed[3] = { 0.0, 0.0, 0.0 };        // zoom, left, top as showFlags() has set them
    bool                      m_namesSettled = false;
    Rml::Vector2f             m_namesFor;
    double                    m_namesZoom = 0.0, m_namesX = 0.0, m_namesY = 0.0;    // and what was seen then
    std::vector<MapLabel>     m_nameBoxes;          // beside m_flags: the name, from the middle of the flag, in pixels
    std::vector<MapLabel>     m_words;              // the names, and what has been ordered at the flags: in pixels of the ground, for this picture
    double                    m_traceAt = 0.0, m_traceFar = 0.0;    // traceMarks()
    std::string               m_traceWho;
    std::map<std::string, std::pair<double, double>> m_traceFrom;
    double                    m_wayAt = 0.0, m_labelsAt = 0.0;      // the last pictures of makeWay() and labels()
    double                         m_pulled = 0.0;                 // when it was pulled last
    double                         m_glideX = 0.0, m_glideY = 0.0; // it goes on a little when it is let go; frames per second
    bool                           m_held = false;

    struct Strip                            // of a band: more vehicles than fit
    {
        double to = 0.0, at = 0.0;
        bool   before = false, after = false;
    };
    Strip                          m_strips[3];         // of nobody, and of side 1 and side 2
    bool                           m_full = false;
    float                          m_endsAbove = -1.0f;     // endsAbove: that height, 0: not on the whole screen, -1: the page has just been loaded

    std::vector<ShownPlace>       m_places;
    std::vector<ShownPerson>      m_people;               // the first m_most of m_everyone
    std::vector<ShownPerson>      m_everyone;
    std::vector<ShownFeed>        m_feed;
    std::size_t                   m_most = static_cast<std::size_t>(-1);
    void showPeople();
    std::vector<const CardPerson*> inPlace(const std::vector<CardPerson>& people) const;
    std::vector<CardPerson>       m_persons;
    std::vector<Glide>            m_glides, m_ringGlides, m_placeGlides;        // beside m_people, m_rings and m_places
    std::vector<CardStand>        m_stands;
    std::vector<Glide*>           m_followed;       // beside m_stands
    double                        m_pixels = 0.0;   // of the shorter side of the plan
    const void*                   m_sheet = nullptr;        // the ground, and where it has been told to be
    double                        m_sheetAt[2] = { 0.0, 0.0 };
    bool standsStill() const { return m_zoom == m_toZoom && m_x == m_toX && m_y == m_toY && m_glideX == 0.0 && m_glideY == 0.0; }
    void traceMarks();
    void aim(Glide& one, const double* to) const;   // it is going to be there
    void follow();                                  // where they are now
    void stand(Rml::Element& one, Glide& place, double left, double top, bool noses, double grows = 1.0) const;
    void drawBeam(Rml::Element& ring, Glide& place);
    void shift();                                   // the ground itself
    void travel(double seconds);
    std::string                   m_with;           // goesWith
    bool                          m_withNew = false;
    double                        m_clock = 0.0;    // seconds, of the pictures
    void glides(std::vector<Glide>& all, std::vector<Glide>& now) const;
    void moveAll();                                 // what glides goes on a little, without the page being laid out anew
    std::vector<double>           m_goneAt;         // beside m_rings: since when it fades away; below 0: it is there
    double                        m_aims = 0.0;
    Rml::String                   m_aimLeft = "0%", m_aimTop = "0%", m_aimWide = "0%", m_aimHigh = "0%", m_aimSpotLeft = "50%", m_aimSpotTop = "50%";
    Band                          m_strip = NoBand;
    bool                          m_banded = false;
    bool                          m_aiming = false;
    std::string                   m_who;            // CardPerson::id that is told about
    double                        m_pointAt[2] = { 0.0, 0.0 };      // where the pointer is on the frame, 0 to 1, while m_pointed
    bool                          m_pointed = false, m_nearing = false;
    std::string                   m_nearKey;        // CardPerson::key of the mark that a press there means
    std::string                   m_tagKey;         // CardPerson::key: tagged()
    Rml::String                   m_tagName;
    bool                          m_tagging = false, m_onFlag = false;
    bool                          m_rounds = false;     // or this place
    double                        m_roundAt[2] = { 0.0, 0.0 };
    int                           m_pickedLine = -1;
    bool                          m_live = false;   // there are people on it
    bool                          m_legend = false, m_sweeps = false, m_crossing = false, m_crossBeyond = false, m_crossBelow = false;
    bool                          m_brief = false;  // what is told is no flag: a few lines
    Rml::String                   m_crossLeft = "0%", m_crossTop = "0%", m_crossAcross, m_crossDown, m_crossSquare;
    void                          sweepNow();       // the line of a scan, for each picture
    Rml::String                   m_sweepLeft = "0%", m_sweepTop = "0%", m_sweepWide = "0%", m_sweepHigh = "0%", m_sweepClasses;
    double                        m_square = 0.0;   // metres
    std::vector<int>              m_groups;
    std::vector<std::vector<int>> m_groupsAt;       // of each flag, those that are open
    int                           m_group = 0;      // the chosen one
    std::vector<CardReady>        m_ready;
    double                        m_side = 0.0;     // of the plan, in dp
    bool                          m_near = false, m_detailed = false;       // close enough for what waits at each flag, and for where each of it stands
    int                           m_hover = -1, m_glanced = -1;
    double                        m_hoverFor = 0.0, m_glancedAt = 0.0;
    bool                          m_glancing = false;
    Rml::String                   m_glanceLeft = "0px", m_glanceTop = "0px", m_glanceName, m_glanceState;
    bool                          m_glanceComes = false;
    Rml::String                   m_glanceWeighs;
    std::vector<ShownVehicle>     m_glanceThings;
    Rml::String                   m_has[3], m_fleet[3];     // of nobody and of each side: flags and vehicles, in words
    bool                          m_ruled = false, m_longTitle = false;
    int                           m_red = 1;        // the side that is red
    std::function<void(int)>      m_choosePlace;
    std::function<bool(double, double, bool)> m_press;
    std::function<bool(float, bool)> m_turn;
    bool                          m_aimCone = false, m_aimFixed = false;        // what he aims looks one way; it stands there, and he turns it
    double                        m_aimAt[2] = { 0.0, 0.0 };        // across and down
    int                           m_aimHeading = 0;
    Rml::String                   m_aimTurn = "none", m_aimTold;
    std::string                   m_snap, m_snapTold;
    bool                          m_snapped = false;
    bool                          m_aimAbove = false, m_aimInside = false;      // where that is written, when there is no room for it below the circle
    void aimAt(double across, double down);
    bool pressedAt(double x, double y, bool right);         // 0 to 1 of the plan
    std::vector<ShownRing>        m_rings;
    bool                          m_placing = false;
    double                        m_loadedAt = -10.0;
    bool                          m_fresh = false;      // nothing has moved on it since it was loaded
    std::set<std::string>         m_hidden;                             // the holes that were there when the page was loaded
    bool                          m_snowAtOnce = false;
    bool                          m_jammed = false, m_snows = false;     // m_snows: it is still to be seen, while it fades away
    int                           m_snow = 0;           // which way the snow lies now
    double                        m_snowFor = 0.0, m_clearFor = 0.0;
    std::function<void(int, double, double)> m_draw;
    std::function<bool(double, double)> m_drawFrom;
    bool                          m_drawing = false;
    double                        m_lastX = 0.0, m_lastZ = 0.0;
    bool metresAt(Rml::Event& event, double& x, double& z) const;
    std::vector<ShownWay>         m_ways;
    std::vector<CardWay>          m_lines;              // beside m_ways
    std::vector<ShownMark>        m_marks;
    double                        m_nearest = 0.0;
    bool                          m_isLive = false;

    int                      m_tab = 0, m_photo = -1;
    std::vector<ShownPhoto>  m_photos;              // those that have been read, and their files
    std::vector<std::string> m_photoFiles;
    bool                     m_photographed = false, m_looking = false;
    Rml::String              m_photoTold;
    bool        m_on = false, m_open = false, m_hatched = false, m_gridded = false, m_named = false, m_delaying = false, m_inset = false, m_insetLeft = false, m_toldRight = false, m_toldHigh = false, m_zoomed = false, m_poled = false, m_choosing = false, m_reaching = false, m_dragged = false;
    Rml::String m_clockTold;
    bool        m_hurries = false;
    Rml::String m_title, m_kind, m_ground = "none", m_hatching = "none", m_origin;
    Rml::String m_groundSize = "100%", m_groundLeft = "0%", m_groundTop = "0%";
    Rml::String m_sheetWidth = "100%", m_sheetHeight = "100%", m_sheetLeft = "0%", m_sheetTop = "0%";
    Rml::String m_seenWidth = "0%", m_seenHeight = "0%", m_seenLeft = "0%", m_seenTop = "0%";   // on the small map of the whole level
    Rml::String m_team[2], m_banner[2] = { "none", "none" }, m_tickets[2], m_flagsOf[2], m_flagIcon[2] = { "none", "none" };
    Rml::String m_free, m_freeIcon = "none";        // the flags of nobody
    bool                      m_pointing = false;
    int                       m_line = -1;
    Rml::String               m_told, m_toldMore, m_toldTake;       // about them, and which flags one takes for them
    int                       m_pick = -1;
    double                    m_beforeZoom = 1.0, m_beforeX = 0.0, m_beforeY = 0.0;     // what was seen when the flag was picked
    bool                      m_picked = false, m_pickedLeft = false;
    Rml::String               m_pickedName, m_pickedState, m_pickedIcon = "none", m_pickedSide[2];
    std::vector<ShownFact>    m_pickedFacts;
    std::vector<ShownVehicle> m_pickedVehicles[2];
    Rml::String m_times = "1";                      // how much closer
    std::vector<ShownChoice>  m_choices, m_levels;
    std::vector<CardRole>     m_roles;              // classes first, then vehicles
    std::vector<ShownRole>    m_classes, m_rides;
    std::set<std::string>     m_only;               // CardRole::id of those that he looks for
    Rml::String               m_onlyTold;
    void tellRoles();
    std::vector<ShownFact>    m_pickedMore;
    Rml::String               m_note;
    bool                      m_chief = false, m_close = false;     // close: a metre is large enough for a soldier and what stands beside him
    std::vector<ShownFlag>    m_flags, m_spots;
    Rml::String               m_links[3];           // from what stands somewhere to the flag that it comes with: nobody's, side 1, side 2
    Rml::String               m_linksLit;           // the same, of what is pointed at
    std::vector<ShownLine>    m_columns, m_rows;
    std::vector<ShownTile>    m_tiles;
    Rml::String               m_tileSize;
    std::vector<ShownVehicle> m_band[3], m_list[3];                 // of nobody's flags, of side 1 and of side 2; the band counts by name
};

} // namespace modernmenu

#endif // MENU_MODERN_CARD_H
