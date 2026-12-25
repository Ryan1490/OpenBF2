// [CHOSEN, not recovered] docs/hud-extended.md. What a HUD file can calculate with: hudBuilder.setNodeShowIf "PrimaryAmmo < 8 && !PrimaryReloadTimeShow".
// The HUD of 2005 knows equal, and, or and not. No engine here: Code/Tests/hud_extended.cpp; the editor reads the same.
#ifndef MENU_HUDEXTENDED_HUDEXPRESSION_H
#define MENU_HUDEXTENDED_HUDEXPRESSION_H

#include "HudAnimation.h"

#include <memory>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

// The time of the HUD: one step for each picture.
struct Clock
{
    double   now = 0.0;                     // seconds
    unsigned frame = 1;                     // another one for each picture
};

// Where a name gets its number or its words from.
struct Source
{
    enum Kind { None, Bool, Int, Float, Double, Text, WideText, Constant, Event };
    Kind        kind = None;
    const void* at = nullptr;               // bool*, int*, float*, double*, const char**, const wchar_t**; of an event: double*, when it was last
    double      fixed = 0.0;                // of a constant
};

class Names
{
public:
    virtual ~Names() {}
    virtual Source      find(const std::string& name) const = 0;
    virtual std::string meant(const std::string& name) const = 0;       // the one that looks like it, or none
};

// A function that a calculation can call, for the manual, the editor and what is told about a mistake.
struct Function
{
    const char* name;
    const char* wants;                      // "x, seconds"
    int         least, most;
    const char* about;
};
const std::vector<Function>& functions();

class Expression
{
public:
    ~Expression();

    // Null: `error` says what is wrong, and `at` is the letter where.
    // `words`: it may also choose among words, "AmmoLow ? 'low' : 'good'"; then wordy() is true, and said() are they.
    static std::unique_ptr<Expression> read(const std::string& text, const Names& names, std::string& error, int& at, bool words = false);

    double             value(const Clock& clock);           // worked out once for each picture
    bool               wordy() const { return !m_said.empty(); }
    const std::string& said(const Clock& clock);
    bool               isTrue(const Clock& clock) { return value(clock) != 0.0; }
    void               forget();                            // a new round: what it has kept over time is gone
    bool               fixed() const;                       // no variable, no time
    const std::string& text() const { return m_text; }
    const std::vector<std::string>& uses() const { return m_uses; }     // the names in it

    struct Step;

private:
    friend class Reader;
    Expression();
    double run(int step, const Clock& clock);

    std::vector<Step>        m_steps;
    int                      m_first = -1;
    std::string              m_text;
    std::vector<std::string> m_uses, m_said;
    std::vector<Source>      m_from;                        // of each of m_said: the variable that has these words, if one does
    double                   m_value = 0.0;
    unsigned                 m_frame = 0;
};

// Words with variables in them: "{SpeedKmh:%d} km/h", "{TimeLeft:%t}", "{PlayerHealth < 0.3 ? 1 : 0}".
class Template
{
public:
    ~Template();
    static std::unique_ptr<Template> read(const std::string& text, const Names& names, std::string& error, int& at);

    const std::string& words(const Clock& clock);
    const std::string& text() const { return m_text; }
    bool               fixed() const;
    void               forget();
    void               roll(double seconds);                // its numbers run to each new value

private:
    Template();
    struct Part
    {
        std::string                 words;          // as they are
        std::unique_ptr<Expression> value;          // or worked out
        Source                      source;         // or the words of a variable
        char                        kind = 0;       // d, f, t (minutes and seconds), s
        int                         width = 0, digits = -1;
        bool                        zeros = false, sign = false, rolls = false;
        Ease                        ease;
    };
    std::vector<Part> m_parts;
    std::string       m_text, m_words;
    unsigned          m_frame = 0;
};

std::string formatted(double value, char kind, int width, int digits, bool zeros, bool sign);
std::string wordsOf(const Source& source);          // of a Text or a WideText, in UTF-8

// A name out of the texts of the game (HUD_TEXT_MENU_SPAWN, or what a weapon is called there) in the language of the player, as the texts of 2005
// show it. The game sets how; without it, and where the texts do not know the name, it stays as it is.
typedef std::string (*Lexicon)(const std::string& name);
void        readWith(Lexicon lexicon);
std::string spoken(const std::string& words);
bool        isTextName(const std::string& words);       // it can be the name of a text of the game: letters, digits and at least one _
bool        hasKeys(const std::string& words);          // #PIUse# is in it, the key of the player for that

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDEXPRESSION_H
