// [CHOSEN, not recovered] docs/match-rules.md, "Vehicles of the commander". On the page where a match is made: which vehicles the commander of each side can let fall, how long until
// the next one, how many in a round. It begins with what the map gives; what is changed is for this match alone and is remembered for that map. Part of ModernMenuUi.cpp's side.
#ifndef MENU_MODERN_DROPS_H
#define MENU_MODERN_DROPS_H

#include "ModernMenuCards.h"
#include "ModernMenuSetup.h"

#include <RmlUi/Core.h>

#include <functional>
#include <string>
#include <vector>

namespace modernmenu {

struct ShownDropSet { Rml::String name, value; bool first = false, last = false, own = false; };            // own: something is said of it
struct ShownDrop { Rml::String icon = "none", name, told; bool open = false, first = false; std::vector<ShownDropSet> sets; };       // first: the one that falls when nobody says which
struct ShownDropOffer { Rml::String icon = "none", name, kind; };

inline bool operator==(const ShownDropSet& a, const ShownDropSet& b) { return a.name == b.name && a.value == b.value && a.first == b.first && a.last == b.last && a.own == b.own; }
inline bool operator==(const ShownDrop& a, const ShownDrop& b) { return a.icon == b.icon && a.name == b.name && a.told == b.told && a.open == b.open && a.first == b.first && a.sets == b.sets; }
inline bool operator==(const ShownDropOffer& a, const ShownDropOffer& b) { return a.icon == b.icon && a.name == b.name && a.kind == b.kind; }

class DropsPanel
{
public:
    typedef std::function<std::string(const std::string&)> Text;
    // Some more of the vehicles of the mod each time, while a page wants all of them; `done`: that is all.
    typedef std::function<const std::vector<CardRide>&(bool& done)> Rides;

    DropsPanel(GameSetup& setup, Matches& matches, Text text) : m_setup(setup), m_matches(matches), m_text(std::move(text)) {}

    void bind(Rml::DataModelConstructor& model, std::function<void(bool click)> changed);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void rides(Rides rides) { m_rides = std::move(rides); }

    // Before a frame; `there`: that part of the page can be seen. `sides`: how the two are called.
    void show(const MapCard* card, const std::string (&sides)[2], bool there);
    bool changed();                         // whether the file is to be written; asked once

private:
    std::vector<dice::hfe::command::drops::Choice> now() const { return of(m_side); }                   // of the side that is shown
    std::vector<dice::hfe::command::drops::Choice> of(int side) const;
    dice::hfe::command::drops::OfMatch match() const;                                                   // of this map; else empty
    void put(const std::vector<dice::hfe::command::drops::Choice>& all, int together);                  // for the side that is shown
    int  together() const;
    const CardRide* rideOf(const std::string& vehicle) const;
    void step(int place, int set, int by);

    GameSetup&           m_setup;
    Matches&             m_matches;
    Text                 m_text;
    Rides                m_rides;
    Rml::DataModelHandle m_model;

    const MapCard* m_card = 0;
    std::string    m_map;                   // the one that it has been shown for
    int            m_side = 1;
    std::string    m_open;                  // the vehicle whose settings are unfolded
    bool           m_folds = false, m_any = false;      // the list can be seen; the match has one of its own, for this side or the other
    Rml::String    m_sum;
    bool           m_changed = false, m_adds = false, m_all = false, m_reads = false, m_own = false;
    int            m_sideShown = 0;
    Rml::String    m_names[2], m_together;
    std::vector<std::string>    m_offered;  // by the places of m_offers
    std::vector<ShownDrop>      m_drops;
    std::vector<ShownDropOffer> m_offers;
};

} // namespace modernmenu

#endif // MENU_MODERN_DROPS_H
