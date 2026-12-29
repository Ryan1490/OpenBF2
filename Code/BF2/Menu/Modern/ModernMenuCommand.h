// [CHOSEN, not recovered] docs/commander.md. The page of the commander (pages/command.rml): his squads, what they want, the map on which he orders, what he can
// use and his installations. Whoever does not command sees who does, what the squads are at and what stands. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_COMMAND_H
#define MENU_MODERN_COMMAND_H

#include "ModernMenuCard.h"
#include "ModernMenuDials.h"
#include "ModernMenuMapMenu.h"
#include "ModernMenuRecord.h"
#include "ModernMenuSpawn.h"
#include "../../Game/Command/Route.h"

namespace modernmenu {

struct ShownBar { Rml::String part = "0%"; int state = 0; };        // of one man: 0 fine, 1 hurt, 2 down, 3 away

struct ShownSoldier                         // of a squad that is unfolded
{
    Rml::String name, icon = "none", told, part = "0%";
    int         id = -1, state = 4;         // state: dice::hfe::squads::State
    bool        leader = false, seen = false, chosen = false;       // seen: he has a camera that can be looked through now
};

struct ShownTroop                           // a squad
{
    Rml::String number, name, count, told, metres;  // metres: how far it has still to go
    Rml::String colour = "#5ab4ff";         // as on the map
    int         tone = 0;                   // 0 nothing to say, 1 on its way, 2 done, 3 it does not work out, 4 it has no order
    bool        chosen = false, own = false, open = false;
    std::vector<ShownBar> bars;
    std::vector<ShownSoldier> men;
};

struct ShownWish                            // of a squad, or advice of the AI
{
    Rml::String icon = "none", name, told, yes;
    bool        advice = false, placed = false;
};

struct ShownRide { Rml::String icon = "none", name, told, left; bool on = false, off = false; };           // a vehicle that can fall; left: how many there still are

struct ShownTool                            // what he can use, or an order
{
    Rml::String icon = "none", name, told, key, part = "0%";
    int         tone = 0;                   // 0 ready, 1 it runs, 2 not yet, 3 it is lost
    bool        armed = false, off = false;
    bool        sets = false, open = false; // there is something to set; that is unfolded below it
    std::vector<ShownDial> dials;           // while it is
    std::vector<ShownRide> rides;           // likewise
    Rml::String cost, hint;                 // cost: how long until the next one with them
};

struct ShownSite { Rml::String name, told, deed; int tone = 0; };       // an installation: 0 fine, 1 damaged, 2 it is gone; deed: what a press on it does

struct ShownEntry { Rml::String at, who, text; int tone = 0; };     // of the log

class CommandPage
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    typedef std::function<Rml::Element*(const char* id)>  Find;     // on the page that is there

    CommandPage(Game& game, Card& card, RecordBlock& record, MapMenu& menu, Text text, std::function<Rml::Vector2i()> size, Find find)
        : m_game(game), m_card(card), m_record(record), m_menu(menu), m_text(std::move(text)), m_size(std::move(size)), m_find(std::move(find)), m_dials(m_text) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void opened();
    void refresh(const SpawnScreen& spawn, double now);
    void leaves();
    bool departs();                             // Enter: what he has drawn a way for flies along it. False: there is none
    bool back();                                // Escape: what is armed is put away, what is open folds. False: it is for the page itself
    bool pressed(int virtualKey);           // one of his keys: Options, Controls, Commander
    bool takes(const std::string& key) const;       // it is one of them, whether it does anything now or not
    bool number(int key);                       // 1 to 9: this squad, on and off
    const CommandScreen& seen() const { return m_now; }
    std::string held() const;                   // the kind of the asset, or the order, that he has in his hand or has unfolded: where the help begins

private:
    bool m_hasEyes = false;                                 // this match has cameras beside the map
    std::string placeAt(double x, double z) const;
    // ---- an arrow from a squad to where it is to go: docs/commander.md, "An arrow is an order"
    void pulled(int phase, double x, double z);
    int  troopAt(double x, double z) const;                 // the squad whose mark is there, 0 for none
    int  deedAt(double& x, double& z) const;                // what an order to that place is: attack, defend, go
    void sends(const std::vector<int>& squads, int order, double x, double z);          // now, or with Shift after what they do
    void arrows(std::vector<CardWay>& ways, std::vector<CardPerson>& marks) const;      // the one that he pulls, and the orders that wait
    int    m_pull = 0;                                      // the squad that he pulls one from
    bool   m_pullMoves = false;
    double m_pullTo[2] = { 0.0, 0.0 };

    void fill();
    void fillSquads();
    void fillWishes();
    void fillTools();
    void dialsOf(const CommandAsset& asset, std::vector<ShownDial>& dials, std::string& cost) const;
    std::string summaryOf(const CommandAsset& asset, const std::vector<ShownDial>& dials) const;
    void setsAt(int at);                    // the arrow beside an asset
    void rideAt(int at);
    const CommandRide* rideOf(const CommandAsset& asset) const;             // the one that would fall now; null: there is nothing to choose
    std::string toldOf(const CommandRide& ride) const;
    std::vector<int> notchesOf(const CommandAsset& asset) const { return m_dials.of(asset); }
    void turnDial(int number, int dial, int by);            // CommandAsset::number: one of its numbers goes up or down
    bool wheel(float by, bool ctrl);        // over the map: its radius
    void dialTo(int dial, int notch);
    void fillSites();
    void fillLog();
    void fillMap();
    void fillRoles();                       // the classes and kinds of vehicles that he can look for on the map
    std::map<std::string, std::string> m_rides;             // CardPerson::role of each kind of vehicle that his side has had here, and its picture
    std::vector<ShownSaid> m_heard;         // what the others have written to him
    bool goalOf(const CommandSquad& squad, double& x, double& z, std::string& icon) const;
    std::vector<std::pair<std::string, std::string>> atFlag(int flag) const;
    void look();                                // the level behind the map
    bool aimed(double x, double y, bool right); // in the picture of a camera, pixels
    bool pressed(double x, double z, bool right);
    bool wantsSquad(const CommandAsset& asset) const;           // on the map. True: it was an order
    // ---- the right button: what can be done at that place, beside the pointer
    void openMenu(double x, double z);
    void spotHere();
    int  m_told = -1;                       // the soldier whom he has pressed in the list, and until when the map shows which one he is
    double m_toldUntil = 0.0;
    void fillMenu();
    void menuPressed(MapMenu::Press what, int id);
    double m_menuAt[2] = { 0.0, 0.0 }, m_livedAt = -10.0;      // m_livedAt: when the man whose camera it is was last there
    std::string m_lived;                        // and what stood over his picture
    bool goesAlong(int squad);
    bool coneOf(const CommandAsset& asset) const { return m_dials.cone(asset, m_dials.of(asset)); }
    // ---- the way of what he is about to send up: docs/command-assets.md, "Along a way"
    int  endNow() const;                    // route::End, of what he has in his hand; Still: it flies to one place
    void wayTool();                         // the left button draws, or it does not any more
    void stepsOn(double x, double z);        // another place of its way
    void traced(int phase, double x, double z);             // drawn with the button held down: off it goes when he lets go
    int  endOnWay() const;                  // what it does at the end of a way that he draws: its dial, else to and fro. route::Still: it flies along none
    void askAt(const CommandAsk& ask, double x, double z);     // yes or no to what a squad wants, beside its mark
    dice::hfe::command::route::Place landing(double x, double z) const;     // there, or at the edge of the level: the server takes nothing beyond it
    double metresNow(double& speed, double& seconds) const; // that it can fly, as its dials stand; 0: nobody has said for how long
    void airWays(std::vector<CardWay>& ways, std::vector<CardMark>& marks) const;       // on the map: of what flies along one, and the one that he draws
    std::string wayTold() const;
    std::vector<dice::hfe::command::route::Place> wayNow() const;           // what he has drawn so far, the hand that still draws included
    const char* pressText() const;
    void choose(int squad, bool more);
    std::vector<int> chosen() const;            // those that are still there; none: nobody
    std::string clock(int seconds) const;
    std::string distance(int metres) const;
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }
    template <class T> void put(std::vector<T>& where, std::vector<T>& with, const char* name);

    Game&                m_game;
    Card&                m_card;
    RecordBlock&         m_record;
    MapMenu&             m_menu;
    Text                 m_text;
    std::function<Rml::Vector2i()> m_size;      // of the page, pixels
    Find                 m_find;
    Rml::DataModelHandle m_model;
    CommandScreen        m_now;
    SpawnScreen          m_spawn;
    std::string          m_askKey;              // CommandAsk::key that the menu of the map is about
    int                  m_contacts = 0;        // Game::contactChanges
    double               m_next = 0.0;
    std::vector<int>     m_picked;              // squads
    int                  m_order = -1, m_tool = -1;         // armed: the next press on the map; into kOrders, CommandAsset::number
    bool                 m_framed = false;      // the map has gone to its flags
    bool                 m_sure = false;        // "give it back" or "vote" has been pressed once
    std::string          m_open;                // "log", "ai"
    double               m_sent = -10.0;
    std::string          m_said;                // what has just been sent
    bool                 m_unsent = false;      // nobody has got it

    bool        m_commands = false, m_apply = false, m_vote = false, m_postSure = false, m_logOpen = false, m_arms = false, m_loose = false, m_speaks = false;
    Rml::String m_chief, m_chiefTold, m_who, m_hint, m_assist, m_looseTold;
    void allOrNone();                           // what the buttons do, and the keys as well
    void orderAt(int at);
    void toolAt(int at);
    void eyesTurn(int by);
    void spanTo(int at);
    void eyes(int player);                      // through whose camera he looks; -1: the map again
    void nextEyes(int by);
    static const int kWhatever = 9000;          // of the menu: whoever is there, by what he is
    static const int kGunner = 1000000;         // m_eyes: he looks from what flies for him, and aims its guns
    int         m_eyes = -1;
    bool        m_sheet = true;             // beside the picture out of his eyes: what he has done, else the assets
    bool        m_looks = false, m_mayLook = false;
    std::map<int, int> m_lastMan;           // squad -> the one of it that he has looked through
    void views(int which);                  // 0 the map, 1 the plan, 2 the cameras
    int  squadOf(int player) const;         // 0: none of his squads
    bool atPlace(int order, double& x, double& z) const;            // what the order means there: a flag, an installation. True: there is one
    double wideOf(const CommandAsset& asset) const;                 // metres around the place, as its dials stand; 0: a point
    std::vector<int> m_unfolded;            // squads whose men are shown
    double      m_asked = -100.0;           // when he has asked for the post
    bool        m_asks = false;
    struct Fired { double x, z, metres, until; };
    std::vector<Fired> m_fired;             // where he has just let something fall
    double      m_clock = 0.0;              // of refresh()
    Rml::String m_eyesKey;                  // the letter of "through his eyes"
    Rml::String m_reach;                    // how far he is from what stands of his
    int         m_reachTone = 0;            // 0 he has everything, 1 he is about to lose something or has, 2 nothing is left
    bool        m_gunner = false, m_refused = false;
    std::vector<dice::hfe::command::route::Place> m_trace, m_hand;          // the places of its way so far; what the hand draws now
    int         m_draws = 0;                // what a pull on the map does: 1 a way for what flies, 2 an order
    bool        m_ways = false, m_wayShort = false;         // he draws one, and it has one place alone so far
    Rml::String m_wayTold;
    bool        m_handMoves = false;
    bool        m_apexed = false;           // what looks one way: the place is chosen, and he turns it
    double      m_apex[2] = { 0.0, 0.0 };
    Rml::String m_eyesTold, m_filter = "day";
    bool        m_mayLive = false;
    int         m_near = 3;                     // which of the four buttons: 0 live, 1, 2, 3 all of it
    Rml::String m_skyTold;
    std::vector<ShownTroop> m_troops;
    std::vector<ShownWish>  m_wishes;
    std::vector<ShownTool>  m_tools, m_orders, m_running;
    std::string             m_ride;             // the vehicle that he has chosen; empty: the first one that is ready
    int                     m_sets = -1;        // whose settings are unfolded: CommandAsset::number; -1: nobody's
    bool                    m_narrowTools = false;                  // more of them than there is room for
    AssetDials              m_dials;            // as he has left them
    std::vector<ShownSite>  m_sites;
    std::vector<ShownEntry> m_log;
};

} // namespace modernmenu

#endif // MENU_MODERN_COMMAND_H
