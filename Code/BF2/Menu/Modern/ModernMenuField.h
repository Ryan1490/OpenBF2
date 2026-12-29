// [CHOSEN, not recovered] docs/squads.md. What our pages show over the match while he plays (pages/field.rml): the squad of the player.
// It lies in a context of its own, whose document stays: coming back from a page reads nothing. Part of ModernMenuUi.cpp's side
// (C++17, RmlUi).
#ifndef MENU_MODERN_FIELD_H
#define MENU_MODERN_FIELD_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>

namespace modernmenu {

struct ShownComrade
{
    Rml::String name, icon, told, health;
    int         state = 0;                  // dice::hfe::squads::State
    bool        whole = false, talks = false;           // whole: more than a bar
};

struct ShownHit                                 // a number over the one who was hit
{
    Rml::String left = "0px", top = "0px", seen = "0", amount;
    bool        head = false, kill = false, grows = false;
};

struct ShownFight
{
    Rml::String damage, shots, about, weapon, picture = "none";
};

struct ShownFall { Rml::String icon = "none", name, told; bool on = false, off = false; };         // a vehicle that can fall

struct ShownSlice                               // of the wheel of the orders
{
    Rml::String name, note, icon = "none", left = "0dp", top = "0dp";
    float       from = 0.0f, to = 0.0f;
    bool        chosen = false, off = false, ready = false;
};

struct ShownSeat
{
    Rml::String number, name, about, health = "0%";
    bool        picked = false, away = false, bar = false;
};

struct ShownMessage                             // of the radio
{
    Rml::String icon = "none", tone, who, age, says, asks, yes, no, left = "0%";
    bool        chosen = false, rail = false;
};

struct ShownPiece { Rml::String text; bool hit = false; };       // of a name: what he has typed of it

struct ShownGuess
{
    std::vector<ShownPiece> pieces;
    Rml::String icon = "none", note;
    bool        picked = false, waits = false;
};

class Field
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    Field(Game& game, Text text) : m_game(game), m_text(std::move(text)) {}
    ~Field();

    bool start();                               // false: it cannot be shown
    void dress();                               // the style, the words or the mod's own page are others
    bool update(int width, int height, float ratio, double now);        // false: there is nothing to draw
    void render() { m_context->Render(); }

private:
    void look();
    void tellKiller(const FieldKiller& now);
    void follow(const FieldMoves& now, int width, int height, float ratio);     // what is somewhere else in every picture
    std::string counted(const char* one, const char* several, int count) const;
    bool load();

    Game&                     m_game;
    Text                      m_text;
    Rml::Context*             m_context = nullptr;
    Rml::ElementDocument*     m_document = nullptr;
    Rml::DataModelHandle      m_model;
    std::vector<ShownComrade> m_mates;
    Rml::String               m_says;                                  // to whom he talks
    bool                      m_down = false;                          // he lies there
    bool                      m_roams = false;                         // or is dead and flies about
    Rml::String               m_roamPace, m_roamHide, m_roamGlide;
    bool                      m_roamGlides = false;
    int                       m_roamBare = 0;                          // he has put all of it away: 1 for a moment, 2
    double                    m_bareAt = -1.0, m_now = 0.0;
    bool                      m_jamMap = false, m_jamLock = false;      // docs/command-assets.md
    Rml::String               m_jamLeft = "0px", m_jamTop = "0px";
    Rml::String               m_left, m_part = "0%", m_medic, m_giveKey, m_gives = "0%";
    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
        m_changed = true;
    }
    void tune();                                // the radio
    std::vector<ShownPiece> marked(const std::string& name, const std::string& typed) const;
    bool                      m_radio = false, m_radioAll = false, m_line = false;
    std::vector<ShownMessage> m_messages;
    std::vector<ShownGuess>   m_guesses;
    Rml::String               m_radioMore, m_radioYes, m_radioNo, m_radioNext, m_typed, m_meant;
    void turn();                                // the wheel
    bool                      m_wheel = false, m_commands = false, m_aims = false;
    std::vector<ShownSlice>   m_slices, m_means;
    std::vector<ShownFall>    m_falls;
    std::vector<ShownSeat>    m_seats;
    Rml::String               m_wheelWho, m_wheelTarget, m_wheelAbout, m_wheelTitle, m_wheelKey, m_needle = "rotate(0deg)", m_needleSeen = "0";
    std::vector<ShownHit>     m_hits;
    Rml::String               m_lost, m_lostLeft = "0px", m_lostTop = "0px", m_lostSeen = "0";
    bool                      m_killer = false, m_killerCard = false, m_watches = false, m_may = false, m_mate = false, m_framed = false;
    Rml::String               m_killerName, m_killerAbout, m_killerLife, m_killerLeft, m_killerKey;
    ShownFight                m_got, m_gave;
    Rml::String               m_frameLeft = "0px", m_frameTop = "0px", m_frameWidth = "0px", m_frameHeight = "0px";
    double                    m_next = 0.0;
    float                     m_ratio = 0.0f;
    bool                      m_followed = false;
    double                    m_settles = 0.0;      // until then the picture goes on by itself
    bool                      m_shown = false, m_changed = true, m_moves = false;       // moves: somebody talks, which is drawn alive
};

} // namespace modernmenu

#endif // MENU_MODERN_FIELD_H
