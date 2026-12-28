// [CHOSEN, not recovered] docs/effects.md. The fx. lines that the files of a mod have said, by template, and which effect stands in for which. No engine here: Code/Tests/effect_book.cpp.
#ifndef GAME_EFFECTS_EFFECTSTORE_H
#define GAME_EFFECTS_EFFECTSTORE_H

#include "../../RendMisc/EffectLines.h"

#include <list>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace effects {

class Store
{
public:
    // `name`: the line after "ObjectTemplate.". False: it counts for nothing, `complaint` says why.
    bool say(const std::string& thing, unsigned of, const std::string& name, const std::vector<std::string>& words, std::string& complaint);
    void forget(const std::string& thing);              // before its lines are read once more: those that add would come twice
    void clear();

    const EffectLines* lines(const std::string& thing) const;
    unsigned           version() const { return m_version; }
    std::size_t        count() const { return m_said.size(); }
    std::string        script(const std::string& thing) const;      // its lines, as a file has them
    float              scale(const std::string& effect) const;      // fx.scale

    // openbf2.effects.replace <old> <new> [meshes]. False: it would go round in a circle. `meshes`: the parts of the old one that are models fly all the same.
    bool               replace(const std::string& old, const std::string& with, bool meshes, std::string& complaint);
    const std::string* insteadOf(const std::string& effect, bool* meshes = 0) const;    // 0: itself

private:
    struct Said { EffectLines lines; std::list<std::string> names; std::vector<std::string> text; };
    struct Other { std::string name; bool meshes; };

    std::map<std::string, Said>        m_said;
    std::map<std::string, float>       m_scales;
    std::map<std::string, Other>       m_instead;
    unsigned                           m_version = 1;
};

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTSTORE_H
