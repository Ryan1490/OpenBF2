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
    Rml::String reachLeft = "0%", reachTop = "0%", reachAcross = "0%", reachAlong = "0%", turn = "none";     // of a flag: where it is taken
    bool        picked = false, box = false;
};

struct ShownVehicle
{
    Rml::String name, icon, count, delay;
    int         line = -1;                  // in MapCard::vehicles; in the band the first of those of that name
    bool        later = false;              // only once its flag is taken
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

struct ShownLine                            // of the grid
{
    Rml::String place, middle, name, metres;  // `metres` from the corner to where the square begins; empty at the corner
};

class Card
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    Card(Game& game, Text text) : m_game(game), m_text(std::move(text)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    // Before every frame. `percent` is that of the server's tickets.
    void show(const std::shared_ptr<const MapCard>& card, int percent);
    void move(double seconds);              // since the last picture: what it was zoomed to is reached in a moment
    bool turns();                           // much of it changes at one stroke with this picture; asked once
    std::string teamName(const std::string& team) const;
    static std::string ticketsOf(const MapCard& card, int side, int percent);     // empty: not told

private:
    void fill(const MapCard& card);
    std::string nameOf(const CardVehicle& vehicle);         // its own, or that of its kind
    void place();
    static void within(double zoom, double& x, double& y);
    void openList(bool open);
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

    bool        m_on = false, m_open = false, m_hatched = false, m_gridded = false, m_named = false, m_inset = false, m_insetLeft = false, m_toldRight = false, m_toldHigh = false, m_zoomed = false, m_poled = false, m_choosing = false, m_reaching = false, m_dragged = false;
    Rml::String m_title, m_kind, m_ground = "none", m_hatching = "none", m_origin;
    Rml::String m_groundSize = "100%", m_groundLeft = "0%", m_groundTop = "0%", m_sheetSize = "100%", m_sheetLeft = "0%", m_sheetTop = "0%";
    Rml::String m_seenSize = "0%", m_seenLeft = "0%", m_seenTop = "0%";  // on the small map of the whole level
    Rml::String m_team[2], m_banner[2] = { "none", "none" }, m_tickets[2], m_held[2], m_heldIcon[2] = { "none", "none" };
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
    std::vector<ShownVehicle> m_band[2], m_list[3], m_gain[2];      // the band counts by name; the list tells those of nobody's flags too
};

} // namespace modernmenu

#endif // MENU_MODERN_CARD_H
