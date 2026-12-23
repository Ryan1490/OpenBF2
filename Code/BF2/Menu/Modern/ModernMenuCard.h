// [CHOSEN, not recovered] docs/modern-menu.md. The card of a level on a page (pages/card.rml): the loading page and that of a
// new game. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_CARD_H
#define MENU_MODERN_CARD_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>
#include <memory>

namespace modernmenu {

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
    Rml::String shift = "0px";              // so far to the side, or over its flag: its name stays within the frame
    bool        above = false;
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

struct ShownChoice                          // of what is on the map
{
    Rml::String name, label;
    bool        on = true;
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
    Rml::String left, top;
    bool        chosen = false, open = true, leader = false;
};

struct ShownLine                            // of the grid
{
    Rml::String place, middle, name, metres;  // `metres` from the corner to where the square begins; empty at the corner
};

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
    void places(const std::vector<SpawnPlace>& places, int chosen, const std::function<void(int group)>& choose);
    bool back();                            // from a photo or the map that has the screen; false: there is none
    bool step(int by);                      // to another one
    bool turns();                           // much of it changes at one stroke with this picture; asked once
    std::string teamName(const std::string& team) const;
    static std::string ticketsOf(const MapCard& card, int side, int percent);     // empty: not told

private:
    // What is drawn, each with a setting "card.<name>".
    enum Layer { Hatching, Grid, Names, Inset, Vehicles, Light, Later, Assets, Guns, Delays, Poles, Reach, LayerCount };
    bool shows(Layer layer) const { return m_options.size() > static_cast<std::size_t>(layer) && m_options[layer] == '1'; }

    void fill(const MapCard& card);
    void fillVehicles(const MapCard& card);
    std::string nameOf(const CardVehicle& vehicle);         // its own, or that of its kind
    Rml::Element* element(const char* id) const;
    void measure();                         // how large the plan is on the page
    void settleNames(Rml::Element& plan, const Rml::Vector2f& size);
    void place();
    double least() const;                   // as far as one gets away: the frame, or all of the ground on the whole screen
    double most() const { return m_full ? 12.0 : 6.0; }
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
    bool                      m_namesSettled = false;
    Rml::Vector2f             m_namesFor;
    double                    m_namesZoom = 0.0, m_namesX = 0.0, m_namesY = 0.0;    // and what was seen then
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

    std::vector<ShownPlace>       m_places;
    std::vector<int>              m_groups;
    std::function<void(int)>      m_choosePlace;

    int                      m_tab = 0, m_photo = -1;
    std::vector<ShownPhoto>  m_photos;              // those that have been read, and their files
    std::vector<std::string> m_photoFiles;
    bool                     m_photographed = false, m_looking = false;
    Rml::String              m_photoTold;
    bool        m_on = false, m_open = false, m_hatched = false, m_gridded = false, m_named = false, m_delaying = false, m_inset = false, m_insetLeft = false, m_toldRight = false, m_toldHigh = false, m_zoomed = false, m_poled = false, m_choosing = false, m_reaching = false, m_dragged = false;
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
    std::vector<ShownChoice>  m_choices;
    std::vector<ShownFlag>    m_flags, m_spots;
    std::vector<ShownLine>    m_columns, m_rows;
    std::vector<ShownTile>    m_tiles;
    Rml::String               m_tileSize;
    std::vector<ShownVehicle> m_band[3], m_list[3];                 // of nobody's flags, of side 1 and of side 2; the band counts by name
};

} // namespace modernmenu

#endif // MENU_MODERN_CARD_H
