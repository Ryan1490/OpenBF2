// [CHOSEN, not recovered] docs/hud-extended.md. A piece of a HUD that is written once and stands in it many times: the lines between hudBuilder.beginModel and endModel,
// with $Name for the values that differ. No engine here: Code/Tests/hud_extended.cpp; the editor reads the same.
#ifndef MENU_HUDEXTENDED_HUDMODEL_H
#define MENU_HUDEXTENDED_HUDMODEL_H

#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

typedef std::vector<std::pair<std::string, std::string>> Values;        // in any case of their names; the last one counts

// "Colour=White" to a name and a value. False: it is none.
bool readValue(const std::string& word, Values& into);
const std::string* valueOf(const Values& values, const std::string& name);

// Values that are written on lines of their own, a line of the console has no more than ten words: the name of a sheet stands for all of them.
class Sheets
{
public:
    void          add(const std::string& sheet, const Values& values);
    const Values* of(const std::string& sheet) const;
    void          clear() { m_all.clear(); }
    bool          read(const std::string& word, Values& into) const;                   // a value or the name of a sheet. False: neither
    std::vector<std::string> names() const;

private:
    std::vector<std::pair<std::string, Values>> m_all;
};

struct Model
{
    std::string              name, file;                                // where it is from
    int                      line = 0;
    Values                   values;                                    // what a value is when nobody says anything else
    std::vector<std::string> lines;
};

// $Colour, or ${Colour} where a letter follows: the longest name that fits. `unknown` gets what is after a $ and no value.
std::string filledIn(const std::string& line, const Values& values, std::string& unknown);
// All of its lines, one below the other.
std::string filledIn(const Model& model, const Values& own, std::vector<std::string>& unknown);

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDMODEL_H
