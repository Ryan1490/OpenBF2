// [CHOSEN, not recovered] docs/commander.md. The page of the commander (pages/command.rml): his squads, what they want, the map on which he orders, what he can
// use and his installations. Whoever does not command sees who does, what the squads are at and what stands. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_COMMAND_H
#define MENU_MODERN_COMMAND_H

#include "ModernMenuCard.h"
#include "ModernMenuRecord.h"

namespace modernmenu {

struct ShownBar { Rml::String part = "0%"; int state = 0; };        // of one man: 0 fine, 1 hurt, 2 down, 3 away

struct ShownTroop                           // a squad
{
    Rml::String number, name, count, told;
    int         tone = 0;                   // 0 nothing to say, 1 on its way, 2 done, 3 it does not work out, 4 it has no order
    bool        chosen = false, own = false;
    std::vector<ShownBar> bars;
};

struct ShownWish                            // of a squad, or advice of the AI
{
    Rml::String icon = "none", name, told, yes;
    bool        advice = false, placed = false;
};

struct ShownTool                            // what he can use, or an order
{
    Rml::String icon = "none", name, told, key, part = "0%";
    int         tone = 0;                   // 0 ready, 1 it runs, 2 not yet, 3 it is lost
    bool        armed = false, off = false;
};

struct ShownNotch { Rml::String name; bool on = false; };
struct ShownDial { Rml::String name; std::vector<ShownNotch> notches; };                // what he sets before he uses it

struct ShownSite { Rml::String name, told; int tone = 0; bool wanted = false; };        // an installation: 0 fine, 1 damaged, 2 it is gone

struct ShownEntry { Rml::String at, who, text; int tone = 0; };     // of the log

struct ShownCamera { Rml::String name, told, age; bool seen = false, alarm = false; int squad = 0, man = -1; };    // of the wall: the last picture of a squad

struct ShownDuty2 { Rml::String icon = "none", text; };             // what somebody does in a step

struct ShownStep                            // of the plan
{
    Rml::String number, title, about;       // about: how long it takes
    int  tone = 1;                          // its colour
    bool chosen = false, on = false, past = false;
    std::vector<ShownDuty2> parts;
};

struct ShownKept { Rml::String name, about; bool chosen = false; };         // a plan that is kept

class CommandPage
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    typedef std::function<Rml::Element*(const char* id)>  Find;     // on the page that is there

    CommandPage(Game& game, Card& card, RecordBlock& record, Text text, std::function<Rml::Vector2i()> size, Find find)
        : m_game(game), m_card(card), m_record(record), m_text(std::move(text)), m_size(std::move(size)), m_find(std::move(find)) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    void opened();
    void refresh(const SpawnScreen& spawn, double now);
    void leaves();
    bool back();                                // Escape: what is armed is put away, what is open folds. False: it is for the page itself
    bool pressed(int virtualKey);           // one of his keys: Options, Controls, Commander
    bool number(int key);                       // 1 to 9: this squad, on and off

private:
    // ---- the plan: docs/battle-plan.md, ModernMenuPlan.cpp
    void bindPlan(Rml::DataModelConstructor& model);
    void fillPlan();
    void planView(bool on);
    void drawn(int phase, double x, double z);              // on the map
    bool erased(double x, double z);                        // what is drawn there, of this step
    void keepPlan();                                        // it has changed
    void openPlan(int place);
    void changeWhen(dice::hfe::plan::Trigger when);
    std::string placeAt(double x, double z) const;
    std::string wordsOf(const dice::hfe::plan::Part& part) const;
    std::string titleOf(const dice::hfe::plan::Plan& plan, int step) const;
    void showPlan(const dice::hfe::plan::Plan& plan, int looked, bool whole);           // on the map
    dice::hfe::plan::Plan m_plan;                           // the one that he draws
    Game::PlanNow         m_onNow;                          // the one that is on
    std::vector<Game::PlanFile> m_files;
    std::vector<dice::hfe::plan::Point> m_line;             // that he draws now
    bool        m_planning = false, m_filesRead = false, m_isOn = false, m_atEnd = false, m_planWhole = false;
    int         m_step = 0, m_file = -1, m_planTool = -1, m_for = 0;
    Rml::String m_whenTitle, m_planHint, m_planGo, m_planOn;
    std::vector<ShownStep> m_steps;
    std::vector<ShownKept> m_kept;
    std::vector<ShownTool> m_whens, m_planTools, m_fors;

    void fill();
    void fillSquads();
    void fillWishes();
    void fillTools();
    void fillDials();
    std::vector<int> notchesOf(const CommandAsset& asset) const;
    void dialTo(int dial, int notch);
    void fillSites();
    void fillLog();
    void fillMap();
    void look();                                // the level behind the map
    void fillWall();
    void placeWall();                           // tells the game where the pictures are, once they have been laid out
    bool aimed(double x, double y, bool right); // in the picture of a camera, pixels
    bool pressed(double x, double z, bool right);           // on the map. True: it was an order
    bool goesAlong(int squad);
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
    Text                 m_text;
    std::function<Rml::Vector2i()> m_size;      // of the page, pixels
    Find                 m_find;
    Rml::DataModelHandle m_model;
    CommandScreen        m_now;
    SpawnScreen          m_spawn;
    double               m_next = 0.0;
    std::vector<int>     m_picked;              // squads
    int                  m_order = -1, m_tool = -1;         // armed: the next press on the map; into kOrders, CommandAsset::number
    bool                 m_framed = false;      // the map has gone to its flags
    bool                 m_sure = false;        // "give it back" or "vote" has been pressed once
    std::string          m_open;                // "log", "ai"
    double               m_sent = -10.0;
    std::string          m_said;                // what has just been sent

    bool        m_commands = false, m_apply = false, m_vote = false, m_postSure = false, m_logOpen = false, m_arms = false, m_loose = false, m_speaks = false;
    Rml::String m_chief, m_chiefTold, m_who, m_hint, m_assist, m_looseTold, m_side[2], m_tickets[2];
    void allOrNone();                           // what the buttons do, and the keys as well
    void orderAt(int at);
    void toolAt(int at);
    void eyesTurn(int by);
    void spanTo(int at);
    void eyes(int player);                      // through whose camera he looks; -1: the map again
    void nextEyes(int by);
    int         m_eyes = -1;
    bool        m_sheet = true;             // beside the picture out of his eyes: what he has done, else the assets
    bool        m_looks = false, m_mayLook = false;
    std::vector<ShownCamera> m_wall;
    bool        m_wallOn = false;
    std::map<int, int> m_lastMan;           // squad -> the one of it that he has looked through
    Rml::String m_eyesKey;                  // the letter of "through his eyes"
    Rml::String m_reach;                    // how far he is from what stands of his
    int         m_reachTone = 0;            // 0 he has everything, 1 he is about to lose something or has, 2 nothing is left
    Rml::String m_eyesTold, m_filter = "day";
    bool        m_mayLive = false;
    int         m_near = 3;                     // which of the four buttons: 0 live, 1, 2, 3 all of it
    Rml::String m_skyTold;
    std::vector<ShownTroop> m_troops;
    std::vector<ShownWish>  m_wishes;
    std::vector<ShownTool>  m_tools, m_orders, m_running;
    std::vector<ShownDial>  m_dials;            // of what is armed
    Rml::String             m_cost;             // how long until the next one with them
    bool                    m_narrowTools = false;                  // more of them than there is room for
    std::map<int, std::vector<int>> m_notches;  // CommandAsset::number: as he has left them
    std::vector<ShownSite>  m_sites;
    std::vector<ShownEntry> m_log;
};

} // namespace modernmenu

#endif // MENU_MODERN_COMMAND_H
